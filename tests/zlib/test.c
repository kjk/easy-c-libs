/*
 * Tests dist/zlib. Usage: test <fixtures dir> <temp dir>
 */
#include <zlib.h>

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

enum { DATA_SIZE = 1024 * 1024 };
static unsigned char data[DATA_SIZE];
static unsigned char packed[DATA_SIZE + 1024];
static unsigned char unpacked[DATA_SIZE];

/* Compressible, but not trivially so. */
static void fill_data(void)
{
	unsigned int x = 12345;
	int i;

	for (i = 0; i < DATA_SIZE; i++) {
		x = x * 1103515245u + 12345u;
		data[i] = (unsigned char)("abcdefgh"[(x >> 16) & 7]);
	}
}

static void test_checksums(void)
{
	static const char txt[] = "hello gzip\n";
	const Bytef *p = (const Bytef *)txt;

	/* Values from the trailer of the output of the gzip program, and from
	 * the definition of adler32. */
	CHECK(crc32(crc32(0L, Z_NULL, 0), p, 11) == 0x56637c39UL);
	CHECK(adler32(adler32(0L, Z_NULL, 0), (const Bytef *)"a", 1) == 0x00620062UL);
}

static void test_compress(void)
{
	uLongf packed_len = sizeof(packed);
	uLongf unpacked_len = sizeof(unpacked);

	CHECK(compress2(packed, &packed_len, data, DATA_SIZE, Z_BEST_COMPRESSION) == Z_OK);
	CHECK(packed_len < DATA_SIZE / 2);
	CHECK(uncompress(unpacked, &unpacked_len, packed, packed_len) == Z_OK);
	CHECK(unpacked_len == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* Output of: printf 'hello gzip\n' | gzip -9n */
static const unsigned char gzip_file[] = {
	0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x03, 0xcb, 0x48,
	0xcd, 0xc9, 0xc9, 0x57, 0x48, 0xaf, 0xca, 0x2c, 0xe0, 0x02, 0x00, 0x39,
	0x7c, 0x63, 0x56, 0x0b, 0x00, 0x00, 0x00,
};

static void test_gzip_program_output(void)
{
	char out[64];
	z_stream s;

	memset(&s, 0, sizeof(s));
	CHECK(inflateInit2(&s, 15 + 16) == Z_OK);
	s.next_in = (Bytef *)gzip_file;
	s.avail_in = sizeof(gzip_file);
	s.next_out = (Bytef *)out;
	s.avail_out = sizeof(out);
	CHECK(inflate(&s, Z_FINISH) == Z_STREAM_END);
	CHECK(s.total_out == 11);
	CHECK(memcmp(out, "hello gzip\n", 11) == 0);
	CHECK(inflateEnd(&s) == Z_OK);
}

/* Writes the gzip format with deflate, reads it with automatic detection. */
static void test_gzip_format_stream(void)
{
	z_stream s;
	uLong packed_len;

	memset(&s, 0, sizeof(s));
	CHECK(deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) == Z_OK);
	s.next_in = data;
	s.avail_in = DATA_SIZE;
	s.next_out = packed;
	s.avail_out = sizeof(packed);
	CHECK(deflate(&s, Z_FINISH) == Z_STREAM_END);
	packed_len = s.total_out;
	CHECK(deflateEnd(&s) == Z_OK);
	CHECK(packed[0] == 0x1f && packed[1] == 0x8b);

	memset(&s, 0, sizeof(s));
	CHECK(inflateInit2(&s, 15 + 32) == Z_OK);
	s.next_in = packed;
	s.avail_in = (uInt)packed_len;
	s.next_out = unpacked;
	s.avail_out = sizeof(unpacked);
	CHECK(inflate(&s, Z_FINISH) == Z_STREAM_END);
	CHECK(s.total_out == DATA_SIZE);
	CHECK(inflateEnd(&s) == Z_OK);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* The gz* file functions, which a .gz file written by a program can use too. */
static void test_gz_file(const char *temp_dir)
{
	char path[1024];
	char buf[64];
	gzFile f;
	int n;

	snprintf(path, sizeof(path), "%s/test.gz", temp_dir);
	f = gzopen(path, "wb9");
	CHECK(f != NULL);
	CHECK(gzwrite(f, data, DATA_SIZE) == DATA_SIZE);
	CHECK(gzprintf(f, "%s %d", "printf", 42) == 9);
	CHECK(gzclose(f) == Z_OK);

	f = gzopen(path, "rb");
	CHECK(f != NULL);
	n = gzread(f, unpacked, DATA_SIZE);
	CHECK(n == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	n = gzread(f, buf, sizeof(buf));
	CHECK(n == 9);
	CHECK(memcmp(buf, "printf 42", 9) == 0);
	CHECK(gzeof(f));
	CHECK(gzclose(f) == Z_OK);
}

struct back_state {
	unsigned char *out;
	size_t used;
};

static unsigned back_in(void *desc, z_const unsigned char **buf)
{
	(void)desc;
	(void)buf;
	return 0;
}

static int back_out(void *desc, unsigned char *buf, unsigned len)
{
	struct back_state *st = (struct back_state *)desc;

	memcpy(st->out + st->used, buf, len);
	st->used += len;
	return 0;
}

/* inflateBack, whose code shares names with inflate. */
static void test_inflate_back(void)
{
	static unsigned char window[32768];
	z_stream s;
	struct back_state st;
	uLong packed_len;

	memset(&s, 0, sizeof(s));
	CHECK(deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK);
	s.next_in = data;
	s.avail_in = DATA_SIZE;
	s.next_out = packed;
	s.avail_out = sizeof(packed);
	CHECK(deflate(&s, Z_FINISH) == Z_STREAM_END);
	packed_len = s.total_out;
	CHECK(deflateEnd(&s) == Z_OK);

	memset(&s, 0, sizeof(s));
	CHECK(inflateBackInit(&s, 15, window) == Z_OK);
	st.out = unpacked;
	st.used = 0;
	s.next_in = packed;
	s.avail_in = (uInt)packed_len;
	CHECK(inflateBack(&s, back_in, NULL, back_out, &st) == Z_STREAM_END);
	CHECK(inflateBackEnd(&s) == Z_OK);
	CHECK(st.used == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	fill_data();

	CHECK(strcmp(zlibVersion(), ZLIB_VERSION) == 0);
	test_checksums();
	test_compress();
	test_gzip_program_output();
	test_gzip_format_stream();
	test_gz_file(argv[2]);
	test_inflate_back();

	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("zlib %s: all tests passed\n", zlibVersion());
	return 0;
}
