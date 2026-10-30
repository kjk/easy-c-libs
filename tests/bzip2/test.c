/*
 * Tests dist/bzip2. Usage: test <fixtures dir> <temp dir>
 */
#include <stdio.h>
#include <bzlib.h>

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
static char data[DATA_SIZE];
static char packed[DATA_SIZE + DATA_SIZE / 50 + 1024];
static char unpacked[DATA_SIZE];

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

static char *read_file(const char *path, unsigned int *size)
{
	FILE *f = fopen(path, "rb");
	long n;
	char *buf;

	if (f == NULL) {
		printf("FAILED to open %s\n", path);
		exit(1);
	}
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = (char *)malloc((size_t)n);
	if (buf == NULL || fread(buf, 1, (size_t)n, f) != (size_t)n)
		exit(1);
	fclose(f);
	*size = (unsigned int)n;
	return buf;
}

static void test_buffer_round_trip(void)
{
	unsigned int packed_len = sizeof(packed);
	unsigned int unpacked_len = sizeof(unpacked);

	CHECK(BZ2_bzBuffToBuffCompress(packed, &packed_len, data, DATA_SIZE, 9, 0, 0) == BZ_OK);
	CHECK(packed_len < DATA_SIZE / 2);
	CHECK(BZ2_bzBuffToBuffDecompress(unpacked, &unpacked_len, packed, packed_len, 0, 0) == BZ_OK);
	CHECK(unpacked_len == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* Small-memory decompression is a separate code path. */
static void test_small_decompress(void)
{
	unsigned int packed_len = sizeof(packed);
	unsigned int unpacked_len = sizeof(unpacked);

	CHECK(BZ2_bzBuffToBuffCompress(packed, &packed_len, data, DATA_SIZE, 1, 0, 30) == BZ_OK);
	CHECK(BZ2_bzBuffToBuffDecompress(unpacked, &unpacked_len, packed, packed_len, 1, 0) == BZ_OK);
	CHECK(unpacked_len == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* Data with long runs, which goes through the fallback sort of blocksort.c. */
static void test_repetitive_data(void)
{
	static char same[100000];
	unsigned int packed_len = sizeof(packed);
	unsigned int unpacked_len = sizeof(unpacked);

	memset(same, 'x', sizeof(same));
	CHECK(BZ2_bzBuffToBuffCompress(packed, &packed_len, same, sizeof(same), 9, 0, 1) == BZ_OK);
	CHECK(packed_len < 1000);
	CHECK(BZ2_bzBuffToBuffDecompress(unpacked, &unpacked_len, packed, packed_len, 0, 0) == BZ_OK);
	CHECK(unpacked_len == sizeof(same));
	CHECK(memcmp(same, unpacked, sizeof(same)) == 0);
}

/* Decompresses a file written by the bzip2 program, with the streaming API. */
static void test_sample_file(const char *fixtures_dir)
{
	char path[1024];
	unsigned int bz2_len, ref_len;
	char *bz2, *ref, *out;
	bz_stream s;

	snprintf(path, sizeof(path), "%s/sample1.bz2", fixtures_dir);
	bz2 = read_file(path, &bz2_len);
	snprintf(path, sizeof(path), "%s/sample1.ref", fixtures_dir);
	ref = read_file(path, &ref_len);
	out = (char *)malloc(ref_len);

	memset(&s, 0, sizeof(s));
	CHECK(BZ2_bzDecompressInit(&s, 0, 0) == BZ_OK);
	s.next_in = bz2;
	s.avail_in = bz2_len;
	s.next_out = out;
	s.avail_out = ref_len;
	CHECK(BZ2_bzDecompress(&s) == BZ_STREAM_END);
	CHECK(s.total_out_lo32 == ref_len);
	CHECK(BZ2_bzDecompressEnd(&s) == BZ_OK);
	CHECK(memcmp(out, ref, ref_len) == 0);
	free(bz2);
	free(ref);
	free(out);
}

static void test_file_api(const char *temp_dir)
{
	char path[1024];
	BZFILE *f;

	snprintf(path, sizeof(path), "%s/test.bz2", temp_dir);
	f = BZ2_bzopen(path, "wb");
	CHECK(f != NULL);
	CHECK(BZ2_bzwrite(f, data, DATA_SIZE) == DATA_SIZE);
	BZ2_bzclose(f);

	f = BZ2_bzopen(path, "rb");
	CHECK(f != NULL);
	CHECK(BZ2_bzread(f, unpacked, DATA_SIZE) == DATA_SIZE);
	BZ2_bzclose(f);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	fill_data();

	test_buffer_round_trip();
	test_small_decompress();
	test_repetitive_data();
	test_sample_file(argv[1]);
	test_file_api(argv[2]);

	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("bzip2 %s: all tests passed\n", BZ2_bzlibVersion());
	return 0;
}
