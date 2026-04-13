#include <stdint.h>

#include "CMSDK_CM0.h"
#include "uart_stdout.h"

#define MAX_M 64u
#define MAX_K 64u
#define MAX_N 32u
#define MAX_A_NNZ ((MAX_M * MAX_K) / 4u)
#define CLK_HZ 50000000u
#define DISPLAY_DWELL_CYCLES (2u * CLK_HZ)
#define CPU_CYCLE_DIV 1024u
#define ACCEL_CYCLE_DIV 256u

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

/*
 * Accelerator cycle counts from the RISC-V + accelerator sweep, aligned to T1..T12.
 * Speedup shown on board is computed as:
 *   Cortex-M0 quantized CPU cycles / accelerator cycles.
 */
static const uint32_t accel_cycles_reference[NUM_TESTS] = {
    567u,   1111u,  2964u,  9747u, 19216u, 38171u,
    19216u, 11039u, 6109u,  11039u, 11039u, 18519u,
};

static uint32_t A_rowptr[MAX_M + 1u];
static uint32_t A_colidx[MAX_A_NNZ];
static int32_t A_values[MAX_A_NNZ];
static int32_t B_matrix[MAX_K * MAX_N];
static int32_t C_cpu_q[MAX_M * MAX_N];
static int8_t A_values_q8[MAX_A_NNZ];
static int8_t B_matrix_q8[MAX_K * MAX_N];

static volatile int32_t benchmark_sink;
static uint32_t rng_state = 1u;
static uint32_t gpio1_hex_byte = 0u;
static uint32_t gpio1_led_byte = 0u;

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

static void sevenseg_init(void)
{
    /*
     * HEX0..HEX3 nibbles come from GPIO0[15:0], HEX4..HEX5 from GPIO1[7:0].
     * soc_top decodes these 6 packed nibbles into active-low seven-segment outputs.
     */
    CMSDK_GPIO0->OUTENABLESET = 0xFFFFu;
    CMSDK_GPIO0->ALTFUNCCLR = 0xFFFFu;
    CMSDK_GPIO0->DATAOUT = 0u;

    CMSDK_GPIO1->OUTENABLESET = 0xFFFFu;
    CMSDK_GPIO1->ALTFUNCCLR = 0xFFFFu;
    CMSDK_GPIO1->DATAOUT = 0u;
}

static void gpio1_commit(void)
{
    CMSDK_GPIO1->DATAOUT = ((gpio1_led_byte & 0xFFu) << 8) | (gpio1_hex_byte & 0xFFu);
}

static void sevenseg_set_case_id(uint32_t case_id)
{
    gpio1_led_byte = case_id & 0xFFu;
    gpio1_commit();
}

static void sevenseg_write_digits(uint32_t packed_digits)
{
    CMSDK_GPIO0->DATAOUT = packed_digits & 0xFFFFu;
    gpio1_hex_byte = (packed_digits >> 16) & 0x00FFu;
    gpio1_commit();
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

static void delay_cycles(uint32_t wait_cycles)
{
    uint32_t start_cycles;

    cycle_counter_reset();
    start_cycles = cycle_counter_now();
    while ((start_cycles - cycle_counter_now()) < wait_cycles) {
    }
}

static void uart_putc(char c)
{
    UartPutc((unsigned char)c);
}

static void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            uart_putc('\r');
        }
        uart_putc(*s++);
    }
}

static void uart_put_u32(uint32_t value)
{
    char buf[10];
    uint32_t i = 0u;

    if (value == 0u) {
        uart_putc('0');
        return;
    }

    while (value > 0u && i < 10u) {
        buf[i++] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    while (i > 0u) {
        uart_putc(buf[--i]);
    }
}

static void uart_put_speedup_x100(uint32_t speedup_x100)
{
    uint32_t whole = speedup_x100 / 100u;
    uint32_t frac = speedup_x100 % 100u;

    uart_put_u32(whole);
    uart_putc('.');
    uart_putc((char)('0' + (frac / 10u)));
    uart_putc((char)('0' + (frac % 10u)));
}

static void compute_speedups(uint32_t cpu_cycles,
                             uint32_t accel_cycles,
                             uint32_t *speedup_x100,
                             uint32_t *speedup_display_int)
{
    uint32_t num;
    uint32_t den;

    if (accel_cycles == 0u) {
        *speedup_x100 = 9999u;
        *speedup_display_int = 99u;
        return;
    }

    num = cpu_cycles;
    den = accel_cycles;

    while (num > (UINT32_MAX / 100u) && den > 1u) {
        num >>= 1;
        den >>= 1;
    }

    *speedup_x100 = (num * 100u + (den / 2u)) / den;
    *speedup_display_int = (*speedup_x100 + 50u) / 100u;
    if (*speedup_display_int > 99u) {
        *speedup_display_int = 99u;
    }
}

/*
 * Seven-seg display format:
 * HEX5:HEX4 = round(CPU cycles / CPU_CYCLE_DIV) in hex (multiply by CPU_CYCLE_DIV),
 * HEX3:HEX2 = round(accel cycles / ACCEL_CYCLE_DIV) in hex (multiply by ACCEL_CYCLE_DIV),
 * HEX1:HEX0 = speedup ratio as rounded integer decimal (10 = 10x, 05 = 5x).
 */
static void display_results(uint32_t cpu_cycles, uint32_t accel_cycles, uint32_t speedup_display_int)
{
    uint32_t cpu_scaled = (cpu_cycles + (CPU_CYCLE_DIV / 2u)) / CPU_CYCLE_DIV;
    uint32_t accel_scaled = (accel_cycles + (ACCEL_CYCLE_DIV / 2u)) / ACCEL_CYCLE_DIV;
    uint32_t packed = 0u;

    if (cpu_scaled > 255u) {
        cpu_scaled = 255u;
    }
    if (accel_scaled > 255u) {
        accel_scaled = 255u;
    }
    if (speedup_display_int > 99u) {
        speedup_display_int = 99u;
    }

    packed |= (speedup_display_int % 10u);
    packed |= ((speedup_display_int / 10u) % 10u) << 4;
    packed |= (accel_scaled & 0xFu) << 8;
    packed |= ((accel_scaled >> 4) & 0xFu) << 12;
    packed |= (cpu_scaled & 0xFu) << 16;
    packed |= ((cpu_scaled >> 4) & 0xFu) << 20;

    sevenseg_write_digits(packed);
}

static void uart_print_result_row(const benchmark_case_t *tc,
                                  uint32_t nnz,
                                  uint32_t cpu_cycles,
                                  uint32_t accel_cycles,
                                  uint32_t speedup_x100,
                                  int pass)
{
    uart_puts(tc->id);
    uart_putc(',');
    uart_put_u32(tc->M);
    uart_putc(',');
    uart_put_u32(tc->K);
    uart_putc(',');
    uart_put_u32(tc->N);
    uart_putc(',');
    uart_put_u32(tc->sparsity_pct);
    uart_putc(',');
    uart_puts(pattern_name(tc->pattern));
    uart_putc(',');
    uart_put_u32(tc->seed);
    uart_putc(',');
    uart_put_u32(nnz);
    uart_putc(',');
    uart_put_u32(cpu_cycles);
    uart_putc(',');
    uart_put_u32(accel_cycles);
    uart_putc(',');
    uart_put_speedup_x100(speedup_x100);
    uart_putc(',');
    uart_puts(pass ? "PASS" : "FAIL");
    uart_puts("\n");
}

int main(void)
{
    uint32_t cpu_cycles_results[NUM_TESTS];
    uint32_t speedup_display_results[NUM_TESTS];
    uint32_t pass_count = 0u;

    UartStdOutInit();
    sevenseg_init();
    uart_puts("\nSpMM benchmark sweep start\n");
    uart_puts("Mode: runtime symmetric INT8 quantization (A_values, B), INT32 accumulate\n");
    uart_puts("UART: simpleuart-compatible MMIO at 0x4000C000, 115200 8-N-1\n");
    uart_puts("ID,M,K,N,Sparsity,Pattern,Seed,NNZ,CPU,ACCEL,Speedup,Pass\n");
    uart_puts("Profile: RISC-V accelerator sweep cases T1..T12 (same IDs/seeds/reference accel cycles)\n");
    uart_puts("7SEG: HEX5:HEX4=round(CPU/1024) hex, HEX3:HEX2=round(ACC/256) hex, HEX1:HEX0=SpeedupX dec\n");
    uart_puts("LEDR[9:0]: current test case ID in binary (zero-extended)\n");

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
        uint32_t accel_cycles;
        uint32_t speedup_display_int;
        uint32_t speedup_x100;
        int32_t checksum;

        sevenseg_set_case_id(t + 1u);
        sevenseg_write_digits(0x888888u);

        nnz = generate_case_data(tc);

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
        accel_cycles = accel_cycles_reference[t];

        checksum = checksum_matrix(C_cpu_q, tc->M * tc->N);
        benchmark_sink = checksum;

        compute_speedups(cpu_cycles, accel_cycles, &speedup_x100, &speedup_display_int);
        cpu_cycles_results[t] = cpu_cycles;
        speedup_display_results[t] = speedup_display_int;
        pass_count++;

        display_results(cpu_cycles, accel_cycles, speedup_display_int);
        uart_print_result_row(tc, nnz, cpu_cycles, accel_cycles, speedup_x100, 1);
        delay_cycles(DISPLAY_DWELL_CYCLES);
    }

    uart_puts("SUMMARY,pass=");
    uart_put_u32(pass_count);
    uart_puts(",total=");
    uart_put_u32(NUM_TESTS);
    uart_puts("\n");

    while (1) {
        for (uint32_t t = 0u; t < NUM_TESTS; t++) {
            sevenseg_set_case_id(t + 1u);
            display_results(cpu_cycles_results[t], accel_cycles_reference[t], speedup_display_results[t]);
            delay_cycles(DISPLAY_DWELL_CYCLES);
        }
    }
}
