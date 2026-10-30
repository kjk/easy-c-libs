/*
 * Tests dist/xz. Usage: test <fixtures dir> <temp dir>
 */
#include <lzma.h>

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

enum { DATA_SIZE = 2 * 1024 * 1024 };
static uint8_t *data;
static uint8_t *packed;
static size_t packed_cap;
static uint8_t *unpacked;

/* Compressible, but not trivially so. */
static void fill_data(void)
{
	unsigned int x = 12345;
	int i;

	for (i = 0; i < DATA_SIZE; i++) {
		x = x * 1103515245u + 12345u;
		data[i] = (uint8_t)("abcdefgh"[(x >> 16) & 7]);
	}
}

static void test_checksums(void)
{
	static const uint8_t txt[] = "123456789";

	/* The standard check values of these algorithms. */
	CHECK(lzma_crc32(txt, 9, 0) == 0xCBF43926u);
	CHECK(lzma_crc64(txt, 9, 0) == 0x995DC9BBDF1939FAull);
	/* CRCs of long inputs take the fast code paths. */
	CHECK(lzma_crc32(data, DATA_SIZE, 0) == lzma_crc32(data + 100, DATA_SIZE - 100, lzma_crc32(data, 100, 0)));
	CHECK(lzma_crc64(data, DATA_SIZE, 0) == lzma_crc64(data + 100, DATA_SIZE - 100, lzma_crc64(data, 100, 0)));
	CHECK(lzma_check_is_supported(LZMA_CHECK_SHA256));
}

static void test_buffer_round_trip(uint32_t preset, lzma_check check)
{
	size_t packed_pos = 0, in_pos = 0, out_pos = 0;
	uint64_t memlimit = UINT64_MAX;

	CHECK(lzma_easy_buffer_encode(preset, check, NULL, data, DATA_SIZE, packed, &packed_pos, packed_cap) == LZMA_OK);
	CHECK(packed_pos < DATA_SIZE / 2);
	CHECK(lzma_stream_buffer_decode(&memlimit, 0, NULL, packed, &in_pos, packed_pos, unpacked, &out_pos, DATA_SIZE) == LZMA_OK);
	CHECK(out_pos == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
}

/* Compresses with the coder, decompresses with lzma_auto_decoder. */
static void run_encoder(lzma_stream *s, size_t *packed_len)
{
	lzma_ret ret;

	s->next_in = data;
	s->avail_in = DATA_SIZE;
	s->next_out = packed;
	s->avail_out = packed_cap;
	do {
		ret = lzma_code(s, LZMA_FINISH);
	} while (ret == LZMA_OK);
	CHECK(ret == LZMA_STREAM_END);
	*packed_len = packed_cap - s->avail_out;
	lzma_end(s);
}

static void check_auto_decode(size_t packed_len)
{
	lzma_stream s = LZMA_STREAM_INIT;
	lzma_ret ret;

	CHECK(lzma_auto_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
	s.next_in = packed;
	s.avail_in = packed_len;
	s.next_out = unpacked;
	s.avail_out = DATA_SIZE;
	do {
		ret = lzma_code(&s, LZMA_FINISH);
	} while (ret == LZMA_OK);
	CHECK(ret == LZMA_STREAM_END);
	CHECK(s.total_out == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	lzma_end(&s);
}

static void test_stream_coders(void)
{
	lzma_stream s = LZMA_STREAM_INIT;
	lzma_options_lzma opt;
	size_t packed_len;

	CHECK(lzma_easy_encoder(&s, 3, LZMA_CHECK_CRC64) == LZMA_OK);
	run_encoder(&s, &packed_len);
	check_auto_decode(packed_len);

	/* The old .lzma format. */
	CHECK(lzma_lzma_preset(&opt, 2) == 0);
	CHECK(lzma_alone_encoder(&s, &opt) == LZMA_OK);
	run_encoder(&s, &packed_len);
	check_auto_decode(packed_len);
}

/* All filters, each of which is its own file. */
static void test_filters(void)
{
	static const lzma_vli ids[] = {
		LZMA_FILTER_X86, LZMA_FILTER_POWERPC, LZMA_FILTER_IA64, LZMA_FILTER_ARM,
		LZMA_FILTER_ARMTHUMB, LZMA_FILTER_ARM64, LZMA_FILTER_SPARC, LZMA_FILTER_RISCV,
		LZMA_FILTER_DELTA,
	};
	lzma_options_lzma opt;
	lzma_options_delta delta;
	size_t i;

	CHECK(lzma_lzma_preset(&opt, 1) == 0);
	memset(&delta, 0, sizeof(delta));
	delta.type = LZMA_DELTA_TYPE_BYTE;
	delta.dist = 4;
	for (i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		lzma_stream s = LZMA_STREAM_INIT;
		lzma_filter filters[3];
		size_t packed_len;

		filters[0].id = ids[i];
		filters[0].options = ids[i] == LZMA_FILTER_DELTA ? (void *)&delta : NULL;
		filters[1].id = LZMA_FILTER_LZMA2;
		filters[1].options = &opt;
		filters[2].id = LZMA_VLI_UNKNOWN;
		filters[2].options = NULL;
		CHECK(lzma_stream_encoder(&s, filters, LZMA_CHECK_CRC32) == LZMA_OK);
		run_encoder(&s, &packed_len);
		check_auto_decode(packed_len);
	}
}

/* Each match finder is separate code in lz_encoder_mf.c. */
static void test_match_finders(void)
{
	static const lzma_match_finder mfs[] = {
		LZMA_MF_HC3, LZMA_MF_HC4, LZMA_MF_BT2, LZMA_MF_BT3, LZMA_MF_BT4,
	};
	size_t i;

	for (i = 0; i < sizeof(mfs) / sizeof(mfs[0]); i++) {
		lzma_stream s = LZMA_STREAM_INIT;
		lzma_options_lzma opt;
		lzma_filter filters[2];
		size_t packed_len;

		CHECK(lzma_lzma_preset(&opt, 1) == 0);
		opt.mf = mfs[i];
		opt.mode = LZMA_MODE_NORMAL;
		opt.nice_len = 32;
		filters[0].id = LZMA_FILTER_LZMA2;
		filters[0].options = &opt;
		filters[1].id = LZMA_VLI_UNKNOWN;
		filters[1].options = NULL;
		CHECK(lzma_stream_encoder(&s, filters, LZMA_CHECK_NONE) == LZMA_OK);
		run_encoder(&s, &packed_len);
		check_auto_decode(packed_len);
	}
}

#ifndef XZ_NO_THREADS
/* Multithreaded compression and decompression. */
static void test_threads(void)
{
	lzma_stream s = LZMA_STREAM_INIT;
	lzma_mt mt;
	lzma_ret ret;
	size_t packed_len;

	memset(&mt, 0, sizeof(mt));
	mt.threads = 2;
	mt.block_size = 256 * 1024;
	mt.preset = 1;
	mt.check = LZMA_CHECK_CRC32;
	CHECK(lzma_stream_encoder_mt(&s, &mt) == LZMA_OK);
	run_encoder(&s, &packed_len);

	memset(&mt, 0, sizeof(mt));
	mt.threads = 2;
	mt.memlimit_threading = UINT64_MAX;
	mt.memlimit_stop = UINT64_MAX;
	CHECK(lzma_stream_decoder_mt(&s, &mt) == LZMA_OK);
	s.next_in = packed;
	s.avail_in = packed_len;
	s.next_out = unpacked;
	s.avail_out = DATA_SIZE;
	do {
		ret = lzma_code(&s, LZMA_FINISH);
	} while (ret == LZMA_OK);
	CHECK(ret == LZMA_STREAM_END);
	CHECK(s.total_out == DATA_SIZE);
	CHECK(memcmp(data, unpacked, DATA_SIZE) == 0);
	lzma_end(&s);
}
#endif

/* Decodes files from upstream's tests. The decoder verifies their checksums. */
static void test_upstream_file(const char *fixtures_dir, const char *name)
{
	static uint8_t in[256 * 1024];
	char path[1024];
	lzma_stream s = LZMA_STREAM_INIT;
	lzma_ret ret;
	FILE *f;
	size_t in_len;

	snprintf(path, sizeof(path), "%s/%s", fixtures_dir, name);
	f = fopen(path, "rb");
	if (f == NULL) {
		printf("FAILED to open %s\n", path);
		failures++;
		return;
	}
	in_len = fread(in, 1, sizeof(in), f);
	fclose(f);

	CHECK(lzma_auto_decoder(&s, UINT64_MAX, 0) == LZMA_OK);
	s.next_in = in;
	s.avail_in = in_len;
	do {
		s.next_out = unpacked;
		s.avail_out = DATA_SIZE;
		ret = lzma_code(&s, LZMA_FINISH);
	} while (ret == LZMA_OK);
	if (ret != LZMA_STREAM_END)
		printf("%s: error %d\n", name, (int)ret);
	CHECK(ret == LZMA_STREAM_END);
	CHECK(s.total_out > 0);
	lzma_end(&s);
}

int main(int argc, char **argv)
{
	if (argc != 3) {
		printf("usage: %s <fixtures dir> <temp dir>\n", argv[0]);
		return 2;
	}
	data = (uint8_t *)malloc(DATA_SIZE);
	unpacked = (uint8_t *)malloc(DATA_SIZE);
	packed_cap = lzma_stream_buffer_bound(DATA_SIZE);
	packed = (uint8_t *)malloc(packed_cap);
	fill_data();

	CHECK(lzma_version_number() == LZMA_VERSION);
	test_checksums();
	test_buffer_round_trip(1, LZMA_CHECK_CRC32);
	test_buffer_round_trip(6, LZMA_CHECK_CRC64);
	test_buffer_round_trip(1 | LZMA_PRESET_EXTREME, LZMA_CHECK_SHA256);
	test_stream_coders();
	test_filters();
	test_match_finders();
#ifndef XZ_NO_THREADS
	test_threads();
#endif
	CHECK(lzma_cputhreads() >= 1);
	CHECK(lzma_physmem() > 0);
	test_upstream_file(argv[1], "good-1-lzma2-1.xz");
	test_upstream_file(argv[1], "good-1-check-crc32.xz");
	test_upstream_file(argv[1], "good-1-check-sha256.xz");
	test_upstream_file(argv[1], "good-1-arm64-lzma2-1.xz");
	test_upstream_file(argv[1], "good-1-delta-lzma2.tiff.xz");
	test_upstream_file(argv[1], "good-unknown_size-with_eopm.lzma");

	free(data);
	free(unpacked);
	free(packed);
	if (failures > 0) {
		printf("%d checks failed\n", failures);
		return 1;
	}
	printf("xz %s: all tests passed\n", lzma_version_string());
	return 0;
}
