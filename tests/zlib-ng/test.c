/*
 * Tests dist/zlib-ng. Usage: test <fixtures dir> <temp dir>
 *
 * The CRC, Adler and copy code is different for each CPU feature, so results
 * are checked against simple implementations in this file and against files
 * written by other programs.
 */
#include <zlib.h>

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

static unsigned char *read_file(const char *dir, const char *name, size_t *size)
{
	char path[1024];
	FILE *f;
	long n;
	unsigned char *buf;

	snprintf(path, sizeof(path), "%s/%s", dir, name);
	f = fopen(path, "rb");
	if (f == NULL) {
		printf("FAILED to open %s\n", path);
		exit(1);
	}
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = (unsigned char *)malloc((size_t)n);
	if (buf == NULL || fread(buf, 1, (size_t)n, f) != (size_t)n)
		exit(1);
	fclose(f);
	*size = (size_t)n;
	return buf;
}

static uint32_t simple_crc32(const unsigned char *p, size_t n)
{
	uint32_t crc = 0xFFFFFFFFu;
	size_t i;
	int b;

	for (i = 0; i < n; i++) {
		crc ^= p[i];
		for (b = 0; b < 8; b++)
			crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	return ~crc;
}

static uint32_t simple_adler32(const unsigned char *p, size_t n)
{
	uint32_t a = 1, b = 0;
	size_t i;

	for (i = 0; i < n; i++) {
		a = (a + p[i]) % 65521;
		b = (b + a) % 65521;
	}
	return (b << 16) | a;
}

/* Lengths and offsets around the sizes at which SIMD loops change. */
static void test_checksums(const unsigned char *data, size_t size)
{
	static const size_t lengths[] = {
		0, 1, 2, 3, 7, 8, 15, 16, 17, 31, 32, 33, 47, 48, 63, 64, 65, 127, 128,
		129, 255, 256, 257, 511, 512, 1024, 4096, 5552, 5553, 16384, 65536, 200000,
	};
	size_t i, off;

	CHECK(crc32(crc32(0L, Z_NULL, 0), (const Bytef *)"123456789", 9) == 0xCBF43926UL);
	CHECK(adler32(adler32(0L, Z_NULL, 0), (const Bytef *)"a", 1) == 0x00620062UL);
	for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
		for (off = 0; off < 5; off++) {
			size_t n = lengths[i];
			const unsigned char *p = data + off;

			if (off + n > size)
				continue;
			if (crc32(crc32(0L, Z_NULL, 0), p, (uInt)n) != simple_crc32(p, n)) {
				printf("FAILED crc32 of length %d at offset %d\n", (int)n, (int)off);
				failures++;
			}
			if (adler32(adler32(0L, Z_NULL, 0), p, (uInt)n) != simple_adler32(p, n)) {
				printf("FAILED adler32 of length %d at offset %d\n", (int)n, (int)off);
				failures++;
			}
		}
	}
}

/* Each level range uses a different strategy, in its own file. */
static void test_levels(const unsigned char *data, size_t size)
{
	uLong cap = compressBound((uLong)size);
	unsigned char *packed = (unsigned char *)malloc(cap);
	unsigned char *unpacked = (unsigned char *)malloc(size);
	int level;

	for (level = 0; level <= 9; level++) {
		uLongf packed_len = cap;
		uLongf unpacked_len = (uLongf)size;

		CHECK(compress2(packed, &packed_len, data, (uLong)size, level) == Z_OK);
		if (level > 0)
			CHECK(packed_len < size);
		CHECK(uncompress(unpacked, &unpacked_len, packed, packed_len) == Z_OK);
		CHECK(unpacked_len == size);
		if (memcmp(data, unpacked, size) != 0) {
			printf("FAILED round trip at level %d\n", level);
			failures++;
		}
	}
	free(packed);
	free(unpacked);
}

/* Other strategies, and a small window so that sliding the hash is used. */
static void test_strategies(const unsigned char *data, size_t size)
{
	static const int strategies[] = { Z_FILTERED, Z_HUFFMAN_ONLY, Z_RLE, Z_FIXED };
	uLong cap = compressBound((uLong)size) + 1024;
	unsigned char *packed = (unsigned char *)malloc(cap);
	unsigned char *unpacked = (unsigned char *)malloc(size);
	size_t i;
	int bits;

	for (i = 0; i < sizeof(strategies) / sizeof(strategies[0]); i++) {
		for (bits = 9; bits <= 15; bits += 6) {
			z_stream s;
			uLong packed_len;

			memset(&s, 0, sizeof(s));
			CHECK(deflateInit2(&s, 6, Z_DEFLATED, bits, 8, strategies[i]) == Z_OK);
			s.next_in = (Bytef *)data;
			s.avail_in = (uInt)size;
			s.next_out = packed;
			s.avail_out = (uInt)cap;
			CHECK(deflate(&s, Z_FINISH) == Z_STREAM_END);
			packed_len = s.total_out;
			CHECK(deflateEnd(&s) == Z_OK);

			memset(&s, 0, sizeof(s));
			CHECK(inflateInit2(&s, bits) == Z_OK);
			s.next_in = packed;
			s.avail_in = (uInt)packed_len;
			s.next_out = unpacked;
			s.avail_out = (uInt)size;
			CHECK(inflate(&s, Z_FINISH) == Z_STREAM_END);
			CHECK(s.total_out == size);
			CHECK(inflateEnd(&s) == Z_OK);
			CHECK(memcmp(data, unpacked, size) == 0);
		}
	}
	free(packed);
	free(unpacked);
}

/* Short repeating patterns go through the special cases of chunkmemset. */
static void test_repeats(void)
{
	enum { SIZE = 100000 };
	static unsigned char data[SIZE], packed[SIZE + 1024], unpacked[SIZE];
	unsigned int period;

	for (period = 1; period <= 70; period++) {
		uLongf packed_len = sizeof(packed);
		uLongf unpacked_len = sizeof(unpacked);
		int i;

		for (i = 0; i < SIZE; i++)
			data[i] = (unsigned char)(i < (int)period ? 'a' + i * 7 % 26 : data[i - period]);
		CHECK(compress2(packed, &packed_len, data, SIZE, 6) == Z_OK);
		CHECK(uncompress(unpacked, &unpacked_len, packed, packed_len) == Z_OK);
		CHECK(unpacked_len == SIZE);
		if (memcmp(data, unpacked, SIZE) != 0) {
			printf("FAILED repeats with period %u\n", period);
			failures++;
		}
	}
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

/* A large file from another program, read with the checksum in its trailer. */
static void test_gz_from_other_program(const char *fixtures_dir)
{
	static unsigned char buf[65536];
	char path[1024];
	gzFile f;
	size_t total = 0;
	int n;

	snprintf(path, sizeof(path), "%s/pigz-2.6.tar.gz", fixtures_dir);
	f = gzopen(path, "rb");
	CHECK(f != NULL);
	if (f == NULL)
		return;
	while ((n = gzread(f, buf, sizeof(buf))) > 0)
		total += (size_t)n;
	CHECK(n == 0);
	CHECK(total > 100000);
	/* A tar file ends with its magic in the first block. */
	CHECK(gzrewind(f) == 0);
	CHECK(gzread(f, buf, 512) == 512);
	CHECK(memcmp(buf + 257, "ustar", 5) == 0);
	CHECK(gzclose(f) == Z_OK);
}

static void test_gz_file(const unsigned char *data, size_t size, const char *temp_dir)
{
	unsigned char *unpacked = (unsigned char *)malloc(size);
	char path[1024];
	char buf[64];
	gzFile f;

	snprintf(path, sizeof(path), "%s/test.gz", temp_dir);
	f = gzopen(path, "wb9");
	CHECK(f != NULL);
	CHECK(gzwrite(f, data, (unsigned)size) == (int)size);
	CHECK(gzprintf(f, "%s %d", "printf", 42) == 9);
	CHECK(gzclose(f) == Z_OK);

	f = gzopen(path, "rb");
	CHECK(f != NULL);
	CHECK(gzread(f, unpacked, (unsigned)size) == (int)size);
	CHECK(memcmp(data, unpacked, size) == 0);
	CHECK(gzread(f, buf, sizeof(buf)) == 9);
	CHECK(memcmp(buf, "printf 42", 9) == 0);
	CHECK(gzeof(f));
	CHECK(gzclose(f) == Z_OK);
	free(unpacked);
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

static void test_inflate_back(const unsigned char *data, size_t size)
{
	static unsigned char window[32768];
	uLong cap = compressBound((uLong)size) + 1024;
	unsigned char *packed = (unsigned char *)malloc(cap);
	unsigned char *unpacked = (unsigned char *)malloc(size);
	z_stream s;
	struct back_state st;
	uLong packed_len;

	memset(&s, 0, sizeof(s));
	CHECK(deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK);
	s.next_in = (Bytef *)data;
	s.avail_in = (uInt)size;
	s.next_out = packed;
	s.avail_out = (uInt)cap;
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
	CHECK(st.used == size);
	CHECK(memcmp(data, unpacked, size) == 0);
	free(packed);
	free(unpacked);
}

int main(int argc, char **argv)
{
	size_t text_size, pdf_size;
	unsigned char *text, *pdf;

	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	text = read_file(argv[1], "lcet10.txt", &text_size);
	pdf = read_file(argv[1], "paper-100k.pdf", &pdf_size);

	CHECK(strcmp(zlibVersion(), ZLIB_VERSION) == 0);
	test_checksums(text, text_size);
	test_levels(text, text_size);
	test_levels(pdf, pdf_size);
	test_strategies(text, text_size);
	test_repeats();
	test_gzip_program_output();
	test_gz_from_other_program(argv[1]);
	test_gz_file(text, text_size, argv[2]);
	test_inflate_back(text, text_size);

	free(text);
	free(pdf);
	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("zlib-ng %s: all tests passed\n", zlibVersion());
	return 0;
}
