/*
 * Tests dist/libarchive-rar. Usage: test <fixtures dir> <temp dir>
 * Expected contents come from libarchive's test_read_format_rar*.c.
 */
#include <archive.h>
#include <archive_entry.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                \
	do {                                                           \
		if (!(cond)) {                                             \
			printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			failures++;                                            \
		}                                                          \
	} while (0)

static const char *fixtures_dir;

static struct archive *open_fixture(const char *name)
{
	char path[1024];
	struct archive *a = archive_read_new();

	snprintf(path, sizeof(path), "%s/%s", fixtures_dir, name);
	archive_read_support_filter_all(a);
	archive_read_support_format_all(a);
	if (archive_read_open_filename(a, path, 10240) != ARCHIVE_OK) {
		printf("FAILED to open %s: %s\n", path, archive_error_string(a));
		exit(1);
	}
	return a;
}

static void check_next(struct archive *a, const char *pathname, la_int64_t size)
{
	struct archive_entry *ae = NULL;

	CHECK(archive_read_next_header(a, &ae) == ARCHIVE_OK);
	if (ae == NULL) {
		printf("%s\n", archive_error_string(a));
		exit(1);
	}
	CHECK(strcmp(archive_entry_pathname(ae), pathname) == 0);
	CHECK(archive_entry_size(ae) == size);
	CHECK(archive_entry_is_encrypted(ae) == 0);
}

static void check_eof(struct archive *a)
{
	struct archive_entry *ae;

	CHECK(archive_read_next_header(a, &ae) == ARCHIVE_EOF);
	CHECK(archive_read_free(a) == ARCHIVE_OK);
}

/* Regenerates the data stored in the rar5 test archives. */
static int verify_data(const uint8_t *p, int magic, int size)
{
	int i;

	for (i = 0; i < size / 4; i++) {
		int k = i + 1;
		int val = k * k - 3 * k + (1 + magic);
		uint32_t expected = val < 0 ? 0 : (uint32_t)val;
		uint32_t got = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 |
		    (uint32_t)p[i * 4 + 2] << 16 | (uint32_t)p[i * 4 + 3] << 24;

		if (got != expected)
			return 0;
	}
	return 1;
}

static void test_rar_stored(void)
{
	static const char txt[] = "test text document\r\n";
	char buf[64];
	struct archive *a = open_fixture("test_read_format_rar.rar.uu");
	struct archive_entry *ae;

	CHECK(archive_read_next_header(a, &ae) == ARCHIVE_OK);
	CHECK(strcmp(archive_entry_pathname(ae), "test.txt") == 0);
	CHECK(archive_read_data(a, buf, sizeof(buf)) == 20);
	CHECK(memcmp(buf, txt, 20) == 0);
	CHECK(archive_filter_code(a, 0) == ARCHIVE_FILTER_UU);
	CHECK(archive_format(a) == ARCHIVE_FORMAT_RAR);

	CHECK(archive_read_next_header(a, &ae) == ARCHIVE_OK);
	CHECK(strcmp(archive_entry_pathname(ae), "testlink") == 0);
	CHECK(strcmp(archive_entry_symlink(ae), "test.txt") == 0);
	CHECK(archive_read_free(a) == ARCHIVE_OK);
}

static void test_rar_compressed(void)
{
	static const char tail[] = "<P STYLE=\"margin-bottom: 0in\"><BR>\n</P>\n</BODY>\n</HTML>";
	enum { size = 20111 };
	static char buf[size];
	size_t tail_len = sizeof(tail) - 1;
	struct archive *a = open_fixture("test_read_format_rar_compress_normal.rar.uu");

	check_next(a, "LibarchiveAddingTest.html", size);
	CHECK(archive_read_data(a, buf, size) == size);
	CHECK(memcmp(buf + size - tail_len, tail, tail_len) == 0);
	CHECK(archive_read_free(a) == ARCHIVE_OK);
}

static void test_rar5_stored(void)
{
	static const char txt[] = "hello libarchive test suite!\n";
	char buf[64];
	struct archive *a = open_fixture("test_read_format_rar5_stored.rar.uu");

	check_next(a, "helloworld.txt", sizeof(txt) - 1);
	CHECK(archive_read_data(a, buf, sizeof(buf)) == (la_ssize_t)sizeof(txt) - 1);
	CHECK(memcmp(buf, txt, sizeof(txt) - 1) == 0);
	CHECK(archive_format(a) == ARCHIVE_FORMAT_RAR_V5);
	check_eof(a);
}

static void test_rar5_solid(void)
{
	enum { size = 4096 };
	static uint8_t buf[size];
	char name[32];
	int i;
	struct archive *a = open_fixture("test_read_format_rar5_multiple_files_solid.rar.uu");

	for (i = 1; i <= 4; i++) {
		snprintf(name, sizeof(name), "test%d.bin", i);
		check_next(a, name, size);
		CHECK(archive_read_data(a, buf, size) == size);
		CHECK(verify_data(buf, i, size));
	}
	check_eof(a);
}

/* The write path and tar format, both separate parts of the amalgamation. */
static void test_tar_round_trip(void)
{
	static const char txt[] = "round trip";
	static char mem[16 * 1024];
	char buf[64];
	size_t used = 0;
	struct archive *w = archive_write_new();
	struct archive *r;
	struct archive_entry *ae = archive_entry_new();

	CHECK(archive_write_set_format_pax_restricted(w) == ARCHIVE_OK);
	CHECK(archive_write_open_memory(w, mem, sizeof(mem), &used) == ARCHIVE_OK);
	archive_entry_set_pathname(ae, "dir/file.txt");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, sizeof(txt) - 1);
	CHECK(archive_write_header(w, ae) == ARCHIVE_OK);
	CHECK(archive_write_data(w, txt, sizeof(txt) - 1) == (la_ssize_t)sizeof(txt) - 1);
	archive_entry_free(ae);
	CHECK(archive_write_free(w) == ARCHIVE_OK);

	r = archive_read_new();
	archive_read_support_format_all(r);
	CHECK(archive_read_open_memory(r, mem, used) == ARCHIVE_OK);
	check_next(r, "dir/file.txt", sizeof(txt) - 1);
	CHECK(archive_read_data(r, buf, sizeof(buf)) == (la_ssize_t)sizeof(txt) - 1);
	CHECK(memcmp(buf, txt, sizeof(txt) - 1) == 0);
	check_eof(r);
}

/* Extracts a solid rar5 file to disk and reads it back. */
static void test_extract_to_disk(const char *temp_dir)
{
	enum { size = 4096 };
	static uint8_t buf[size];
	char path[1024];
	FILE *f;
	struct archive *a = open_fixture("test_read_format_rar5_multiple_files_solid.rar.uu");
	struct archive *disk = archive_write_disk_new();
	struct archive_entry *ae;

	snprintf(path, sizeof(path), "%s/extracted.bin", temp_dir);
	CHECK(archive_read_next_header(a, &ae) == ARCHIVE_OK);
	archive_entry_set_pathname(ae, path);
	CHECK(archive_read_extract2(a, ae, disk) == ARCHIVE_OK);
	CHECK(archive_read_free(a) == ARCHIVE_OK);
	CHECK(archive_write_free(disk) == ARCHIVE_OK);

	f = fopen(path, "rb");
	CHECK(f != NULL);
	if (f != NULL) {
		CHECK(fread(buf, 1, size, f) == size);
		CHECK(verify_data(buf, 1, size));
		fclose(f);
	}
}

#ifdef _WIN32
/* Digests and encryption use the system's BCrypt by default on Windows. */
static void test_windows_crypto(void)
{
	static const char sha256_hello[] =
	    "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824";
	static char mem[16 * 1024];
	char buf[16];
	size_t used = 0;
	struct archive *a = archive_write_new();
	struct archive_entry *ae = archive_entry_new();
	struct archive_entry *read_ae;

	CHECK(archive_write_set_format_zip(a) == ARCHIVE_OK);
	CHECK(archive_write_set_options(a, "zip:encryption=aes256") == ARCHIVE_OK);
	CHECK(archive_write_set_passphrase(a, "secret") == ARCHIVE_OK);
	CHECK(archive_write_open_memory(a, mem, sizeof(mem), &used) == ARCHIVE_OK);
	archive_entry_set_pathname(ae, "a.txt");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, 5);
	CHECK(archive_write_header(a, ae) == ARCHIVE_OK);
	CHECK(archive_write_data(a, "hello", 5) == 5);
	CHECK(archive_write_free(a) == ARCHIVE_OK);

	a = archive_read_new();
	archive_read_support_format_zip(a);
	CHECK(archive_read_add_passphrase(a, "secret") == ARCHIVE_OK);
	CHECK(archive_read_open_memory(a, mem, used) == ARCHIVE_OK);
	CHECK(archive_read_next_header(a, &read_ae) == ARCHIVE_OK);
	CHECK(archive_entry_is_encrypted(read_ae) != 0);
	CHECK(archive_read_data(a, buf, sizeof(buf)) == 5);
	CHECK(memcmp(buf, "hello", 5) == 0);
	CHECK(archive_read_free(a) == ARCHIVE_OK);

	used = 0;
	a = archive_write_new();
	CHECK(archive_write_set_format_mtree(a) == ARCHIVE_OK);
	CHECK(archive_write_set_options(a, "mtree:sha256=1") == ARCHIVE_OK);
	CHECK(archive_write_open_memory(a, mem, sizeof(mem) - 1, &used) == ARCHIVE_OK);
	CHECK(archive_write_header(a, ae) == ARCHIVE_OK);
	CHECK(archive_write_data(a, "hello", 5) == 5);
	CHECK(archive_write_free(a) == ARCHIVE_OK);
	archive_entry_free(ae);
	mem[used] = 0;
	CHECK(strstr(mem, sha256_hello) != NULL);
}
#endif

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	fixtures_dir = argv[1];

	CHECK(archive_version_number() == ARCHIVE_VERSION_NUMBER);
	test_rar_stored();
	test_rar_compressed();
	test_rar5_stored();
	test_rar5_solid();
	test_tar_round_trip();
	test_extract_to_disk(argv[2]);
#ifdef _WIN32
	test_windows_crypto();
#endif

	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("%s: all tests passed\n", archive_version_string());
	return 0;
}
