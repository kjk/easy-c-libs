/*
 * Tests dist/libarchive-rar compiled with the compression libraries in dist/.
 * Each library is tested if its define is set, so this also works with just
 * some of them. See docs/libarchive-rar.md.
 * Usage: test_compression <fixtures dir> <temp dir>
 */
#include <archive.h>
#include <archive_entry.h>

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

enum { DATA_SIZE = 256 * 1024, ARCHIVE_CAP = 4 * 1024 * 1024 };
static char data[DATA_SIZE];
static char unpacked[DATA_SIZE];
static char *mem;

/* Compressible, but not trivially so. */
static void fill_data(void)
{
	unsigned int x = 12345;
	int i;

	for (i = 0; i < DATA_SIZE; i++) {
		x = x * 1103515245u + 12345u;
		data[i] = "abcdefgh"[(x >> 16) & 7];
	}
}

typedef int (*setup_fn)(struct archive *);

static void write_and_read(const char *what, setup_fn format, setup_fn filter, const char *options, int filter_code)
{
	struct archive *w = archive_write_new();
	struct archive *r;
	struct archive_entry *ae = archive_entry_new();
	size_t used = 0;
	la_ssize_t n;

	if (format(w) != ARCHIVE_OK || (filter != NULL && filter(w) != ARCHIVE_OK)) {
		printf("FAILED %s: %s\n", what, archive_error_string(w));
		failures++;
		archive_entry_free(ae);
		archive_write_free(w);
		return;
	}
	if (options != NULL)
		CHECK(archive_write_set_options(w, options) == ARCHIVE_OK);
	CHECK(archive_write_open_memory(w, mem, ARCHIVE_CAP, &used) == ARCHIVE_OK);
	archive_entry_set_pathname(ae, "data.bin");
	archive_entry_set_mode(ae, AE_IFREG | 0644);
	archive_entry_set_size(ae, DATA_SIZE);
	CHECK(archive_write_header(w, ae) == ARCHIVE_OK);
	CHECK(archive_write_data(w, data, DATA_SIZE) == DATA_SIZE);
	archive_entry_free(ae);
	CHECK(archive_write_free(w) == ARCHIVE_OK);
	if (used >= DATA_SIZE)
		printf("FAILED %s: %d bytes compressed to %d\n", what, (int)DATA_SIZE, (int)used);
	CHECK(used < DATA_SIZE);

	r = archive_read_new();
	archive_read_support_filter_all(r);
	archive_read_support_format_all(r);
	CHECK(archive_read_open_memory(r, mem, used) == ARCHIVE_OK);
	if (archive_read_next_header(r, &ae) != ARCHIVE_OK) {
		printf("FAILED %s: %s\n", what, archive_error_string(r));
		failures++;
		archive_read_free(r);
		return;
	}
	CHECK(strcmp(archive_entry_pathname(ae), "data.bin") == 0);
	n = archive_read_data(r, unpacked, DATA_SIZE);
	if (n != DATA_SIZE)
		printf("FAILED %s: read %d: %s\n", what, (int)n, archive_error_string(r));
	CHECK(n == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	if (filter_code >= 0)
		CHECK(archive_filter_code(r, 0) == filter_code);
	CHECK(archive_read_free(r) == ARCHIVE_OK);
	printf("ok %s\n", what);
}

#ifdef HAVE_ZLIB_H
/* Output of: printf 'hello gzip\n' | gzip -9n */
static const unsigned char gzip_file[] = {
	0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x03, 0xcb, 0x48,
	0xcd, 0xc9, 0xc9, 0x57, 0x48, 0xaf, 0xca, 0x2c, 0xe0, 0x02, 0x00, 0x39,
	0x7c, 0x63, 0x56, 0x0b, 0x00, 0x00, 0x00,
};

static void test_gzip_program_output(void)
{
	char buf[64];
	struct archive *r = archive_read_new();
	struct archive_entry *ae;

	archive_read_support_filter_gzip(r);
	archive_read_support_format_raw(r);
	CHECK(archive_read_open_memory(r, gzip_file, sizeof(gzip_file)) == ARCHIVE_OK);
	CHECK(archive_read_next_header(r, &ae) == ARCHIVE_OK);
	CHECK(archive_read_data(r, buf, sizeof(buf)) == 11);
	CHECK(memcmp(buf, "hello gzip\n", 11) == 0);
	CHECK(archive_read_free(r) == ARCHIVE_OK);
}
#endif

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	mem = (char *)malloc(ARCHIVE_CAP);
	fill_data();
	printf("%s\n", archive_version_details());

#ifdef HAVE_ZLIB_H
	CHECK(archive_zlib_version() != NULL);
	write_and_read("tar.gz", archive_write_set_format_pax_restricted, archive_write_add_filter_gzip, NULL, ARCHIVE_FILTER_GZIP);
	write_and_read("zip deflate", archive_write_set_format_zip, NULL, NULL, -1);
	write_and_read("7z deflate", archive_write_set_format_7zip, NULL, "7zip:compression=deflate", -1);
	test_gzip_program_output();
#endif
#ifdef HAVE_BZLIB_H
	CHECK(archive_bzlib_version() != NULL);
	write_and_read("tar.bz2", archive_write_set_format_pax_restricted, archive_write_add_filter_bzip2, NULL, ARCHIVE_FILTER_BZIP2);
	write_and_read("7z bzip2", archive_write_set_format_7zip, NULL, "7zip:compression=bzip2", -1);
#endif
#ifdef HAVE_LZMA_H
	CHECK(archive_liblzma_version() != NULL);
	write_and_read("tar.xz", archive_write_set_format_pax_restricted, archive_write_add_filter_xz, NULL, ARCHIVE_FILTER_XZ);
	write_and_read("tar.xz threaded", archive_write_set_format_pax_restricted, archive_write_add_filter_xz, "xz:threads=2", ARCHIVE_FILTER_XZ);
	write_and_read("tar.lzma", archive_write_set_format_pax_restricted, archive_write_add_filter_lzma, NULL, ARCHIVE_FILTER_LZMA);
	write_and_read("7z lzma2", archive_write_set_format_7zip, NULL, "7zip:compression=lzma2", -1);
#endif
#ifdef HAVE_LZ4_H
	CHECK(archive_liblz4_version() != NULL);
	write_and_read("tar.lz4", archive_write_set_format_pax_restricted, archive_write_add_filter_lz4, NULL, ARCHIVE_FILTER_LZ4);
	write_and_read("tar.lz4 high", archive_write_set_format_pax_restricted, archive_write_add_filter_lz4, "lz4:compression-level=9", ARCHIVE_FILTER_LZ4);
#endif
#ifdef HAVE_ZSTD_H
	CHECK(archive_libzstd_version() != NULL);
	write_and_read("tar.zst", archive_write_set_format_pax_restricted, archive_write_add_filter_zstd, NULL, ARCHIVE_FILTER_ZSTD);
#endif

	free(mem);
	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("all tests passed\n");
	return 0;
}
