#include <stdint.h>

#include "CMSDK_CM0.h"
#include "uart_stdout.h"

#define MAX_M 64u
#define MAX_K 64u
#define MAX_N 32u
#define MAX_A_NNZ ((MAX_M * MAX_K) / 2u)

typedef enum
{
    PATTERN_UNIFORM = 0,
    PATTERN_ROW_SKEWED,
    PATTERN_CLUSTERED
} pattern_t;

typedef struct
{
    const char *id;
    uint32_t M;
    uint32_t K;
    uint32_t N;
    uint32_t sparsity_pct;
    pattern_t pattern;
    uint32_t seed;
} benchmark_case_t;

static const benchmark_case_t benchmark_cases[] = {
    {"T1", 8u, 8u, 8u, 75u, PATTERN_UNIFORM, 0x1001u},
    {"T2", 16u, 16u, 8u, 75u, PATTERN_UNIFORM, 0x1002u},
    {"T3", 32u, 32u, 8u, 75u, PATTERN_UNIFORM, 0x1003u},
    {"T4", 64u, 64u, 8u, 75u, PATTERN_UNIFORM, 0x1004u},
    {"T5", 64u, 64u, 16u, 75u, PATTERN_UNIFORM, 0x1005u},
    {"T6", 64u, 64u, 32u, 75u, PATTERN_UNIFORM, 0x1006u},
    {"T7", 32u, 32u, 32u, 50u, PATTERN_UNIFORM, 0x1007u},
    {"T8", 32u, 32u, 32u, 75u, PATTERN_UNIFORM, 0x1008u},
    {"T9", 32u, 32u, 32u, 90u, PATTERN_UNIFORM, 0x1009u},
    {"T10", 32u, 32u, 32u, 75u, PATTERN_ROW_SKEWED, 0x100Au},
    {"T11", 32u, 32u, 32u, 75u, PATTERN_CLUSTERED, 0x100Bu},
    {"T12", 64u, 64u, 32u, 90u, PATTERN_UNIFORM, 0x100Cu},
};

#define NUM_TESTS ((uint32_t)(sizeof(benchmark_cases) / sizeof(benchmark_cases[0])))

static uint32_t A_rowptr[MAX_M + 1u];
static uint32_t A_colidx[MAX_A_NNZ];
static int32_t A_values[MAX_A_NNZ];
static int32_t B_matrix[MAX_K * MAX_N];
static int32_t C_cpu_q[MAX_M * MAX_N];
static int8_t A_values_q8[MAX_A_NNZ];
static int8_t B_matrix_q8[MAX_K * MAX_N];

static volatile int32_t benchmark_sink;
static uint32_t rng_state = 1u;

int main(void);

void *memcpy(void *dest, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dest;
    const unsigned char *s = (const unsigned char *)src;

    for (unsigned int i = 0; i < n; i++) {
        d[i] = s[i];
    }

    return dest;
}

void *memset(void *dest, int value, unsigned int n)
{
    unsigned char *d = (unsigned char *)dest;

    for (unsigned int i = 0; i < n; i++) {
        d[i] = (unsigned char)value;
    }

    return dest;
}

void _start(void)
{
    (void)main();

    while (1) {
    }
}

static void uart_puts_raw(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            UartPutc('\r');
        }
        UartPutc((unsigned char)*s++);
    }
}

static void uart_put_u32(uint32_t value)
{
    char buf[10];
    unsigned idx = 0u;

    if (value == 0u) {
        UartPutc('0');
        return;
    }

    while (value > 0u) {
        buf[idx++] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    while (idx > 0u) {
        UartPutc((unsigned char)buf[--idx]);
    }
}

static void uart_put_i32(int32_t value)
{
    if (value < 0) {
        UartPutc('-');
        uart_put_u32((uint32_t)(-value));
        return;
    }

    uart_put_u32((uint32_t)value);
}

static const char *pattern_name(pattern_t pattern)
{
    switch (pattern) {
    case PATTERN_UNIFORM:
        return "uniform";
    case PATTERN_ROW_SKEWED:
        return "row_skewed";
    case PATTERN_CLUSTERED:
        return "clustered";
    default:
        return "unknown";
    }
}

static inline void rng_seed(uint32_t seed)
{
    rng_state = seed ? seed : 1u;
}

static inline uint32_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static inline uint32_t rng_range(uint32_t limit)
{
    return limit ? (rng_next() % limit) : 0u;
}

static inline uint32_t i32_abs_u32(int32_t value)
{
    return (value < 0) ? (uint32_t)(-value) : (uint32_t)value;
}

static void min_max_i32(const int32_t *arr, uint32_t len, int32_t *min_v, int32_t *max_v)
{
    int32_t mn = 0;
    int32_t mx = 0;

    if (len > 0u) {
        mn = arr[0];
        mx = arr[0];
        for (uint32_t i = 1u; i < len; i++) {
            if (arr[i] < mn) {
                mn = arr[i];
            }
            if (arr[i] > mx) {
                mx = arr[i];
            }
        }
    }

    *min_v = mn;
    *max_v = mx;
}

static int8_t quantize_i32_to_i8(int32_t value, uint32_t max_abs)
{
    int32_t q;
    uint32_t abs_v;

    if (max_abs == 0u) {
        return 0;
    }

    abs_v = i32_abs_u32(value);
    q = (int32_t)((abs_v * 127u + (max_abs / 2u)) / max_abs);
    if (value < 0) {
        q = -q;
    }

    if (q > 127) {
        q = 127;
    }
    if (q < -128) {
        q = -128;
    }
    return (int8_t)q;
}

static void quantize_array_i32_to_i8(const int32_t *src, uint32_t len, uint32_t max_abs, int8_t *dst)
{
    for (uint32_t i = 0u; i < len; i++) {
        dst[i] = quantize_i32_to_i8(src[i], max_abs);
    }
}

static uint32_t target_nnz_from_sparsity(uint32_t M, uint32_t K, uint32_t sparsity_pct)
{
    uint32_t total = M * K;
    uint32_t dense_pct;

    if (sparsity_pct > 100u) {
        sparsity_pct = 100u;
    }

    dense_pct = 100u - sparsity_pct;
    return (total * dense_pct + 50u) / 100u;
}

static uint32_t choose_clustered_column(uint32_t K)
{
    uint32_t block_w = K / 4u;
    uint32_t max_start;
    uint32_t starts[3];
    uint32_t c;

    if (block_w < 2u) {
        block_w = (K >= 2u) ? 2u : 1u;
    }
    if (block_w > K) {
        block_w = K;
    }

    max_start = K - block_w;
    starts[0] = 0u;
    starts[1] = K / 3u;
    starts[2] = (2u * K) / 3u;

    if (starts[1] > max_start) {
        starts[1] = max_start;
    }
    if (starts[2] > max_start) {
        starts[2] = max_start;
    }

    if (rng_range(100u) < 80u) {
        c = rng_range(3u);
        return starts[c] + rng_range(block_w);
    }
    return rng_range(K);
}

static uint32_t assign_row_nnz(const benchmark_case_t *tc, uint32_t target_nnz, uint16_t *row_nnz)
{
    uint32_t added_total = 0u;

    for (uint32_t i = 0u; i < tc->M; i++) {
        row_nnz[i] = 0u;
    }

    for (uint32_t i = 0u; i < target_nnz; i++) {
        uint32_t row;
        uint32_t added = 0u;

        if (tc->pattern == PATTERN_UNIFORM) {
            row = i % tc->M;
        } else if (tc->pattern == PATTERN_ROW_SKEWED) {
            uint32_t hot_rows = tc->M / 4u;
            if (hot_rows == 0u) {
                hot_rows = 1u;
            }

            if (rng_range(100u) < 70u) {
                row = rng_range(hot_rows);
            } else {
                row = rng_range(tc->M);
            }
        } else {
            uint32_t block_h = tc->M / 4u;
            uint32_t starts[3];
            uint32_t c;

            if (block_h == 0u) {
                block_h = 1u;
            }

            starts[0] = 0u;
            starts[1] = tc->M / 3u;
            starts[2] = (2u * tc->M) / 3u;

            if (rng_range(100u) < 85u) {
                c = rng_range(3u);
                row = starts[c] + rng_range(block_h);
                if (row >= tc->M) {
                    row = tc->M - 1u;
                }
            } else {
                row = rng_range(tc->M);
            }
        }

        if (row_nnz[row] < tc->K) {
            row_nnz[row]++;
            added = 1u;
        } else {
            for (uint32_t probe = 0u; probe < tc->M; probe++) {
                uint32_t rr = (row + probe + 1u) % tc->M;
                if (row_nnz[rr] < tc->K) {
                    row_nnz[rr]++;
                    added = 1u;
                    break;
                }
            }
        }

        if (!added) {
            break;
        }
        added_total++;
    }

    return added_total;
}

static uint32_t generate_sparse_A_csr(const benchmark_case_t *tc, uint32_t target_nnz)
{
    uint16_t row_nnz[MAX_M];
    uint8_t used_cols[MAX_K];
    uint32_t row_cols[MAX_K];
    uint32_t pos = 0u;

    (void)assign_row_nnz(tc, target_nnz, row_nnz);

    A_rowptr[0] = 0u;

    for (uint32_t r = 0u; r < tc->M; r++) {
        uint32_t cnt = row_nnz[r];
        uint32_t filled = 0u;

        for (uint32_t i = 0u; i < tc->K; i++) {
            used_cols[i] = 0u;
        }

        for (uint32_t i = 0u; i < cnt; i++) {
            uint32_t col;
            uint32_t tries = 0u;

            if (tc->pattern == PATTERN_CLUSTERED) {
                col = choose_clustered_column(tc->K);
            } else {
                col = rng_range(tc->K);
            }

            while (used_cols[col] && tries < tc->K) {
                col = (col + 1u) % tc->K;
                tries++;
            }

            if (used_cols[col]) {
                break;
            }

            used_cols[col] = 1u;
            row_cols[filled++] = col;
        }

        for (uint32_t i = 1u; i < filled; i++) {
            uint32_t key = row_cols[i];
            uint32_t j = i;
            while (j > 0u && row_cols[j - 1u] > key) {
                row_cols[j] = row_cols[j - 1u];
                j--;
            }
            row_cols[j] = key;
        }

        for (uint32_t i = 0u; i < filled; i++) {
            if (pos >= MAX_A_NNZ) {
                break;
            }

            A_colidx[pos] = row_cols[i];
            A_values[pos] = (int32_t)rng_range(2047u) - 1023;
            if (A_values[pos] == 0) {
                A_values[pos] = 1;
            }
            pos++;
        }

        A_rowptr[r + 1u] = pos;
    }

    return pos;
}

static void generate_dense_B(uint32_t K, uint32_t N)
{
    uint32_t total = K * N;

    for (uint32_t i = 0u; i < total; i++) {
        B_matrix[i] = (int32_t)rng_range(2047u) - 1023;
        if (B_matrix[i] == 0) {
            B_matrix[i] = -1;
        }
    }
}

static uint32_t generate_case_data(const benchmark_case_t *tc)
{
    uint32_t target_nnz = target_nnz_from_sparsity(tc->M, tc->K, tc->sparsity_pct);

    if (target_nnz > MAX_A_NNZ) {
        target_nnz = MAX_A_NNZ;
    }

    rng_seed(tc->seed);
    generate_dense_B(tc->K, tc->N);
    return generate_sparse_A_csr(tc, target_nnz);
}

__attribute__((noinline)) static void spmm_cpu_q8(uint32_t M,
                                                  uint32_t N,
                                                  uint32_t *rowptr,
                                                  uint32_t *colidx,
                                                  int8_t *values_q8,
                                                  int8_t *B_q8,
                                                  int32_t *C)
{
    for (uint32_t i = 0u; i < M * N; i++) {
        C[i] = 0;
    }

    for (uint32_t row = 0u; row < M; row++) {
        uint32_t row_start = rowptr[row];
        uint32_t row_end = rowptr[row + 1u];

        for (uint32_t idx = row_start; idx < row_end; idx++) {
            uint32_t col = colidx[idx];
            int32_t val = (int32_t)values_q8[idx];

            for (uint32_t n = 0u; n < N; n++) {
                C[row * N + n] += val * (int32_t)B_q8[col * N + n];
            }
        }
    }
}

static int32_t checksum_matrix(const int32_t *matrix, uint32_t count)
{
    int32_t checksum = 0;

    for (uint32_t i = 0u; i < count; i++) {
        checksum += matrix[i];
    }

    return checksum;
}

static void led_init(void)
{
    CMSDK_GPIO0->OUTENABLESET = 0x03FFu;
    CMSDK_GPIO0->ALTFUNCCLR = 0x03FFu;
    CMSDK_GPIO0->DATAOUT = 0u;
}

static void led_write(uint32_t value)
{
    CMSDK_GPIO0->DATAOUT = value & 0x03FFu;
}

static void cycle_counter_reset(void)
{
    CMSDK_TIMER0->CTRL = 0u;
    CMSDK_TIMER0->RELOAD = 0xFFFFFFFFu;
    CMSDK_TIMER0->VALUE = 0xFFFFFFFFu;
    CMSDK_TIMER0->INTCLEAR = 1u;
    CMSDK_TIMER0->CTRL = CMSDK_TIMER_CTRL_EN_Msk;
}

static uint32_t cycle_counter_now(void)
{
    return CMSDK_TIMER0->VALUE;
}

static void uart_print_result_row(const benchmark_case_t *tc, uint32_t nnz, uint32_t cpu_cycles, int32_t checksum)
{
    uart_puts_raw(tc->id);
    UartPutc(',');
    uart_put_u32(tc->M);
    UartPutc(',');
    uart_put_u32(tc->K);
    UartPutc(',');
    uart_put_u32(tc->N);
    UartPutc(',');
    uart_put_u32(tc->sparsity_pct);
    UartPutc(',');
    uart_puts_raw(pattern_name(tc->pattern));
    UartPutc(',');
    uart_put_u32(nnz);
    UartPutc(',');
    uart_put_u32(cpu_cycles);
    UartPutc(',');
    uart_put_i32(checksum);
    uart_puts_raw("\n");
}

int main(void)
{
    uint32_t total_cycles = 0u;
    uint32_t total_nnz = 0u;
    uint32_t test_count = 0u;

    UartStdOutInit();
    led_init();
    cycle_counter_reset();

    uart_puts_raw("\nSpMM benchmark sweep start\n");
    uart_puts_raw("Mode: runtime symmetric INT8 quantization (A_values, B), INT32 accumulate\n");
    uart_puts_raw("Platform: Cortex-M0 software baseline on FPGA\n");
    uart_puts_raw("Timer: CMSDK TIMER0 internal clock\n");
    uart_puts_raw("ID,M,K,N,Sparsity,Pattern,NNZ,CPU,Checksum\n");

    for (uint32_t t = 0u; t < NUM_TESTS; t++) {
        const benchmark_case_t *tc = &benchmark_cases[t];
        uint32_t nnz;
        uint32_t max_abs_a;
        uint32_t max_abs_b;
        int32_t min_a;
        int32_t max_a;
        int32_t min_b;
        int32_t max_b;
        uint32_t start_cycles;
        uint32_t end_cycles;
        uint32_t cpu_cycles;
        int32_t checksum;

        led_write(0x200u | (t & 0x1Fu));

        nnz = generate_case_data(tc);
        total_nnz += nnz;

        min_max_i32(A_values, nnz, &min_a, &max_a);
        min_max_i32(B_matrix, tc->K * tc->N, &min_b, &max_b);

        max_abs_a = i32_abs_u32(min_a);
        if (i32_abs_u32(max_a) > max_abs_a) {
            max_abs_a = i32_abs_u32(max_a);
        }

        max_abs_b = i32_abs_u32(min_b);
        if (i32_abs_u32(max_b) > max_abs_b) {
            max_abs_b = i32_abs_u32(max_b);
        }

        quantize_array_i32_to_i8(A_values, nnz, max_abs_a, A_values_q8);
        quantize_array_i32_to_i8(B_matrix, tc->K * tc->N, max_abs_b, B_matrix_q8);

        cycle_counter_reset();
        start_cycles = cycle_counter_now();
        spmm_cpu_q8(tc->M, tc->N, A_rowptr, A_colidx, A_values_q8, B_matrix_q8, C_cpu_q);
        end_cycles = cycle_counter_now();
        cpu_cycles = start_cycles - end_cycles;

        checksum = checksum_matrix(C_cpu_q, tc->M * tc->N);
        benchmark_sink = checksum;
        total_cycles += cpu_cycles;
        test_count++;

        led_write(((t + 1u) & 0x1Fu) | ((cpu_cycles >> 5) & 0x3E0u));
        uart_print_result_row(tc, nnz, cpu_cycles, checksum);
    }

    uart_puts_raw("SUMMARY,total_tests=");
    uart_put_u32(test_count);
    uart_puts_raw(",total_nnz=");
    uart_put_u32(total_nnz);
    uart_puts_raw(",total_cycles=");
    uart_put_u32(total_cycles);
    uart_puts_raw("\n");

    led_write(0x3C0u | (test_count & 0x3Fu));

    while (1) {
    }
}
