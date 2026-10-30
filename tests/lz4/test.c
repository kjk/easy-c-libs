/*
 * Tests dist/lz4. Usage: test <fixtures dir> <temp dir>
 */
#include <lz4.h>
#include <lz4hc.h>
#include <lz4frame.h>
#include <lz4file.h>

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
static char data[DATA_SIZE];
static char *packed;
static int packed_cap;
static char unpacked[DATA_SIZE];

/* Compressible, but not trivially so. */
static void fill_data(void)
{
	unsigned int x = 12345;
	int i;

	for (i = 0; i < DATA_SIZE; i++) {
		x = x * 1103515245u + 12345u;
		data[i] = "abcd"[(x >> 16) & 3];
		if ((x >> 8) % 16 == 0 && i > 1000) {
			int len = (int)((x >> 20) % 200) + 4;
			int from = i - 1000;
			while (len-- > 0 && i < DATA_SIZE - 1)
				data[++i] = data[from++];
		}
	}
}

static void test_block(void)
{
	int n = LZ4_compress_default(data, packed, DATA_SIZE, packed_cap);

	CHECK(n > 0 && n < DATA_SIZE);
	CHECK(LZ4_decompress_safe(packed, unpacked, n, DATA_SIZE) == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

static void test_hc(void)
{
	int fast = LZ4_compress_default(data, packed, DATA_SIZE, packed_cap);
	int n = LZ4_compress_HC(data, packed, DATA_SIZE, packed_cap, LZ4HC_CLEVEL_MAX);

	CHECK(n > 0 && n < fast);
	CHECK(LZ4_decompress_safe(packed, unpacked, n, DATA_SIZE) == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* Compresses in two parts that refer to each other. */
static void test_stream(void)
{
	LZ4_stream_t *enc = LZ4_createStream();
	LZ4_streamDecode_t *dec = LZ4_createStreamDecode();
	int half = DATA_SIZE / 2;
	int n1 = LZ4_compress_fast_continue(enc, data, packed, half, packed_cap, 1);
	int n2 = LZ4_compress_fast_continue(enc, data + half, packed + n1, half, packed_cap - n1, 1);

	CHECK(n1 > 0 && n2 > 0);
	CHECK(LZ4_decompress_safe_continue(dec, packed, unpacked, n1, half) == half);
	CHECK(LZ4_decompress_safe_continue(dec, packed + n1, unpacked + half, n2, half) == half);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	LZ4_freeStream(enc);
	LZ4_freeStreamDecode(dec);
}

/* The frame format, with its checksums using xxhash. */
static void test_frame(void)
{
	LZ4F_preferences_t prefs;
	LZ4F_dctx *dctx;
	size_t cap;
	char *frame;
	size_t n, src = 0, dst = DATA_SIZE;

	memset(&prefs, 0, sizeof(prefs));
	prefs.frameInfo.contentChecksumFlag = LZ4F_contentChecksumEnabled;
	prefs.frameInfo.blockChecksumFlag = LZ4F_blockChecksumEnabled;
	prefs.compressionLevel = LZ4HC_CLEVEL_MIN;
	cap = LZ4F_compressFrameBound(DATA_SIZE, &prefs);
	frame = (char *)malloc(cap);
	n = LZ4F_compressFrame(frame, cap, data, DATA_SIZE, &prefs);
	if (LZ4F_isError(n)) {
		printf("FAILED LZ4F_compressFrame: %s\n", LZ4F_getErrorName(n));
		exit(1);
	}

	CHECK(!LZ4F_isError(LZ4F_createDecompressionContext(&dctx, LZ4F_VERSION)));
	src = n;
	CHECK(LZ4F_decompress(dctx, unpacked, &dst, frame, &src, NULL) == 0);
	CHECK(dst == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);

	/* A corrupted frame must fail the checksum. */
	frame[n / 2] ^= 1;
	LZ4F_resetDecompressionContext(dctx);
	src = n;
	dst = DATA_SIZE;
	CHECK(LZ4F_isError(LZ4F_decompress(dctx, unpacked, &dst, frame, &src, NULL)));
	LZ4F_freeDecompressionContext(dctx);
	free(frame);
}

static void test_file_api(const char *temp_dir)
{
	char path[1024];
	FILE *f;
	LZ4_writeFile_t *w;
	LZ4_readFile_t *r;
	size_t total = 0;

	snprintf(path, sizeof(path), "%s/test.lz4", temp_dir);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	CHECK(!LZ4F_isError(LZ4F_writeOpen(&w, f, NULL)));
	CHECK(LZ4F_write(w, data, DATA_SIZE) == DATA_SIZE);
	CHECK(!LZ4F_isError(LZ4F_writeClose(w)));
	fclose(f);

	f = fopen(path, "rb");
	CHECK(f != NULL);
	CHECK(!LZ4F_isError(LZ4F_readOpen(&r, f)));
	while (total < DATA_SIZE) {
		size_t n = LZ4F_read(r, unpacked + total, DATA_SIZE - total);
		if (LZ4F_isError(n) || n == 0)
			break;
		total += n;
	}
	CHECK(total == DATA_SIZE);
	CHECK(!LZ4F_isError(LZ4F_readClose(r)));
	fclose(f);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	fill_data();
	packed_cap = LZ4_compressBound(DATA_SIZE);
	packed = (char *)malloc((size_t)packed_cap);

	CHECK(LZ4_versionNumber() == LZ4_VERSION_NUMBER);
	CHECK(LZ4F_getVersion() == LZ4F_VERSION);
	test_block();
	test_hc();
	test_stream();
	test_frame();
	test_file_api(argv[2]);

	free(packed);
	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("lz4 %s: all tests passed\n", LZ4_versionString());
	return 0;
}
