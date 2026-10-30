/*
 * Tests dist/zstd. Usage: test <fixtures dir> <temp dir>
 */
#include <zstd.h>
#include <zstd_errors.h>
#include <zdict.h>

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

enum { DATA_SIZE = 4 * 1024 * 1024 };
static char *data;
static char *packed;
static size_t packed_cap;
static char *unpacked;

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

static void test_levels(void)
{
	static const int levels[] = { -5, 1, 3, 9, 19 };
	size_t i;

	/* Each level range uses a separate strategy, in a separate file. */
	for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
		/* The highest level is too slow for all the data. */
		size_t size = levels[i] > 9 ? DATA_SIZE / 16 : DATA_SIZE;
		size_t n = ZSTD_compress(packed, packed_cap, data, size, levels[i]);

		CHECK(!ZSTD_isError(n));
		CHECK(n < size);
		CHECK(ZSTD_getFrameContentSize(packed, n) == size);
		CHECK(ZSTD_decompress(unpacked, DATA_SIZE, packed, n) == size);
		CHECK(memcmp(data, unpacked, size) == 0);
	}
}

static void test_streaming(void)
{
	ZSTD_CCtx *cctx = ZSTD_createCCtx();
	ZSTD_DCtx *dctx = ZSTD_createDCtx();
	ZSTD_inBuffer in = { data, DATA_SIZE, 0 };
	ZSTD_outBuffer out = { packed, packed_cap, 0 };
	ZSTD_inBuffer in2;
	ZSTD_outBuffer out2 = { unpacked, DATA_SIZE, 0 };
	size_t left;

	CHECK(!ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_checksumFlag, 1)));
	do {
		left = ZSTD_compressStream2(cctx, &out, &in, ZSTD_e_end);
		CHECK(!ZSTD_isError(left));
	} while (left != 0 && !ZSTD_isError(left));

	in2.src = packed;
	in2.size = out.pos;
	in2.pos = 0;
	while (in2.pos < in2.size) {
		left = ZSTD_decompressStream(dctx, &out2, &in2);
		if (ZSTD_isError(left)) {
			CHECK(!"ZSTD_decompressStream failed");
			break;
		}
	}
	CHECK(out2.pos == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	ZSTD_freeCCtx(cctx);
	ZSTD_freeDCtx(dctx);
}

/* Fails with an error if the library was built without threads. */
static void test_threads(void)
{
	ZSTD_CCtx *cctx = ZSTD_createCCtx();
	size_t n;

	CHECK(!ZSTD_isError(ZSTD_CCtx_setParameter(cctx, ZSTD_c_nbWorkers, 2)));
	n = ZSTD_compress2(cctx, packed, packed_cap, data, DATA_SIZE);
	CHECK(!ZSTD_isError(n));
	CHECK(ZSTD_decompress(unpacked, DATA_SIZE, packed, n) == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	ZSTD_freeCCtx(cctx);
}

/* Trains a dictionary, which uses the dictBuilder files. */
static void test_dictionary(void)
{
	enum { SAMPLES = 2000, SAMPLE_SIZE = 500, DICT_CAP = 16 * 1024 };
	static size_t sizes[SAMPLES];
	static char dict[DICT_CAP];
	static char sample[SAMPLE_SIZE];
	ZSTD_CCtx *cctx = ZSTD_createCCtx();
	ZSTD_DCtx *dctx = ZSTD_createDCtx();
	size_t dict_size, n, plain;
	int i;

	for (i = 0; i < SAMPLES; i++)
		sizes[i] = SAMPLE_SIZE;
	/* Samples share strings, which is what a dictionary is good at. */
	for (i = 0; i < SAMPLES * SAMPLE_SIZE; i += SAMPLE_SIZE) {
		int j;
		for (j = 0; j < SAMPLE_SIZE; j += 50)
			memcpy(data + i + j, "{\"name\":\"value\",\"other_key\":\"another value\",\"id\":", 50);
		memcpy(data + i + 100, &i, sizeof(i));
	}
	dict_size = ZDICT_trainFromBuffer(dict, DICT_CAP, data, sizes, SAMPLES);
	CHECK(!ZDICT_isError(dict_size));
	if (ZDICT_isError(dict_size)) {
		printf("%s\n", ZDICT_getErrorName(dict_size));
	} else {
		memcpy(sample, data, SAMPLE_SIZE);
		plain = ZSTD_compress(packed, packed_cap, sample, SAMPLE_SIZE, 3);
		n = ZSTD_compress_usingDict(cctx, packed, packed_cap, sample, SAMPLE_SIZE, dict, dict_size, 3);
		CHECK(!ZSTD_isError(n));
		CHECK(n < plain);
		CHECK(ZSTD_decompress_usingDict(dctx, unpacked, SAMPLE_SIZE, packed, n, dict, dict_size) == SAMPLE_SIZE);
		CHECK(memcmp(sample, unpacked, SAMPLE_SIZE) == 0);
	}
	ZSTD_freeCCtx(cctx);
	ZSTD_freeDCtx(dctx);
	fill_data();
}

/* A frame from upstream's test files, written by another zstd build. */
static void test_upstream_file(const char *fixtures_dir)
{
	char path[1024];
	static char in[256];
	FILE *f;
	size_t in_len;
	ZSTD_DCtx *dctx = ZSTD_createDCtx();
	ZSTD_inBuffer ib;
	ZSTD_outBuffer ob;
	size_t total = 0, r = 1;

	snprintf(path, sizeof(path), "%s/rle-first-block.zst", fixtures_dir);
	f = fopen(path, "rb");
	CHECK(f != NULL);
	if (f == NULL)
		return;
	in_len = fread(in, 1, sizeof(in), f);
	fclose(f);
	CHECK(in_len == 45);

	ib.src = in;
	ib.size = in_len;
	ib.pos = 0;
	while (ib.pos < ib.size) {
		ob.dst = unpacked;
		ob.size = DATA_SIZE;
		ob.pos = 0;
		r = ZSTD_decompressStream(dctx, &ob, &ib);
		if (ZSTD_isError(r))
			break;
		total += ob.pos;
	}
	CHECK(!ZSTD_isError(r));
	CHECK(r == 0);
	CHECK(total > 0);
	ZSTD_freeDCtx(dctx);
}

static void test_errors(void)
{
	size_t n = ZSTD_decompress(unpacked, DATA_SIZE, "not zstd data", 13);

	CHECK(ZSTD_isError(n));
	CHECK(ZSTD_getErrorCode(n) == ZSTD_error_prefix_unknown);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	data = (char *)malloc(DATA_SIZE);
	unpacked = (char *)malloc(DATA_SIZE);
	packed_cap = ZSTD_compressBound(DATA_SIZE);
	packed = (char *)malloc(packed_cap);
	fill_data();

	CHECK(ZSTD_versionNumber() == ZSTD_VERSION_NUMBER);
	test_levels();
	test_streaming();
	test_threads();
	test_dictionary();
	test_upstream_file(argv[1]);
	test_errors();

	free(data);
	free(unpacked);
	free(packed);
	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("zstd %s: all tests passed\n", ZSTD_versionString());
	return 0;
}
