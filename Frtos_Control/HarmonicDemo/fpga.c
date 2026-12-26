#include "fpga.h"
#include <string.h>
#include "meter.h"
#include "gd32f30x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "log.h"

enum { BASE_WORDS = POINTS + 4, WORDS = BASE_WORDS + 2 };
static uint16_t rx[WORDS+1], dummy;
static uint16_t *const frame = rx + 1;
static bool quad, identified, mode, fallback;
static TaskHandle_t owner;

void DMA0_Channel1_IRQHandler(void)
{
    BaseType_t wake = pdFALSE;
    dma_flag_clear(DMA0, DMA_CH1, DMA_FLAG_G);
    vTaskNotifyGiveFromISR(owner, &wake);
    portYIELD_FROM_ISR(wake);
}

void fpga_set_mode(bool high)
{
    mode = high;
    if (identified) gpio_bit_write(GPIOA, GPIO_PIN_1, high ? SET : RESET);
}

void fpga_init(void)
{
    owner = xTaskGetCurrentTaskHandle();
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_SPI0);
    rcu_periph_clock_enable(RCU_DMA0);
    gpio_bit_set(GPIOA, GPIO_PIN_4);
    fpga_set_mode(false);
    gpio_init(GPIOA, GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_4);
    gpio_init(GPIOA, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_5 | GPIO_PIN_7);
    gpio_init(GPIOA, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_6);
    nvic_irq_enable(DMA0_Channel1_IRQn, 6, 0);
}

static void transfer_init(uint16_t *tx, unsigned words)
{
    spi_i2s_deinit(SPI0);
    spi_parameter_struct spi = {
        .device_mode = SPI_MASTER, .trans_mode = SPI_TRANSMODE_FULLDUPLEX,
        .frame_size = SPI_FRAMESIZE_16BIT, .nss = SPI_NSS_SOFT,
        .endian = SPI_ENDIAN_MSB, .clock_polarity_phase = SPI_CK_PL_LOW_PH_1EDGE,
        .prescale = SPI_PSC_128
    };
    spi_init(SPI0, &spi);
    spi_nss_internal_high(SPI0);
    spi_dma_enable(SPI0, SPI_DMA_RECEIVE);
    spi_dma_enable(SPI0, SPI_DMA_TRANSMIT);
    spi_enable(SPI0);
    dma_parameter_struct d = {
        .periph_addr = (uint32_t)&SPI_DATA(SPI0), .memory_addr = (uint32_t)frame,
        .periph_width = DMA_PERIPHERAL_WIDTH_16BIT, .memory_width = DMA_MEMORY_WIDTH_16BIT,
        .memory_inc = DMA_MEMORY_INCREASE_ENABLE, .direction = DMA_PERIPHERAL_TO_MEMORY,
        .priority = DMA_PRIORITY_HIGH, .number = words
    };
    dma_deinit(DMA0, DMA_CH1);
    dma_init(DMA0, DMA_CH1, &d);
    dma_interrupt_enable(DMA0, DMA_CH1, DMA_INT_FTF);
    d.memory_addr = (uint32_t)(tx ? tx : &dummy);
    d.memory_inc = tx ? DMA_MEMORY_INCREASE_ENABLE : DMA_MEMORY_INCREASE_DISABLE;
    d.direction = DMA_MEMORY_TO_PERIPHERAL;
    dma_deinit(DMA0, DMA_CH2);
    dma_init(DMA0, DMA_CH2, &d);
}

// 8 numbered chunks. Queue copies each line before the buffer is reused.
static void publish(void)
{
    static const char hex[] = "0123456789ABCDEF";
    char text[65];
    for (unsigned i = 0; i < POINTS; i += 16) {
        for (unsigned j = 0; j < 64; ++j)
            text[j] = hex[(frame[2+i+j/4] >> (12-4*(j%4))) & 15];
        text[64] = 0;
        LOG_INFO("WAVE %u %s", i/16, text);
        if (i == 48) vTaskDelay(pdMS_TO_TICKS(12));
    }
}

static bool exchange(uint16_t *tx, unsigned words)
{
    transfer_init(tx, words);
    ulTaskNotifyTake(pdTRUE, 0);
    dma_channel_enable(DMA0, DMA_CH1);
    gpio_bit_reset(GPIOA, GPIO_PIN_4);
    // Allow CS to propagate through the FPGA synchronizer before the first clock.
    vTaskDelay(pdMS_TO_TICKS(2));
    dma_channel_enable(DMA0, DMA_CH2);
    bool ok = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(15)) != 0;
    dma_channel_disable(DMA0, DMA_CH2);
    dma_channel_disable(DMA0, DMA_CH1);
    for (unsigned i = 0; i < 10000 && (SPI_STAT(SPI0) & SPI_STAT_TRANS); ++i) {}
    gpio_bit_set(GPIOA, GPIO_PIN_4);
    return ok && !(SPI_STAT(SPI0) & SPI_STAT_TRANS);
}

// V3.0 framing from GD32F303CBT6/User/fpga_link.c. A query remains single
// lane so a rebooted host can negotiate without first driving PA2/PA3.
static bool wait_spi(uint32_t mask, uint32_t expected)
{
    for (unsigned n = 0; n < 10000; ++n)
        if ((SPI_STAT(SPI0) & mask) == expected) return true;
    return false;
}

static bool quad_transfer(const uint16_t *settings)
{
    const bool read = settings == NULL;
    const unsigned pins = GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_6;
    spi_i2s_deinit(SPI0);
    spi_parameter_struct spi = {
        .device_mode = SPI_MASTER, .trans_mode = SPI_TRANSMODE_FULLDUPLEX,
        .frame_size = SPI_FRAMESIZE_8BIT, .nss = SPI_NSS_SOFT,
        .endian = SPI_ENDIAN_MSB, .clock_polarity_phase = SPI_CK_PL_LOW_PH_1EDGE,
        .prescale = SPI_PSC_32
    };
    spi_init(SPI0, &spi);
    spi_nss_internal_high(SPI0);
    SPI_QCTL(SPI0) = 0;
    spi_enable(SPI0);
    gpio_init(GPIOA, GPIO_MODE_AF_PP, GPIO_OSPEED_50MHZ, pins);
    if (read) {
        // RX[0] holds four dummy nibbles. RX[1..134] is native little-endian.
        dma_parameter_struct d = {
            .periph_addr = (uint32_t)&SPI_DATA(SPI0), .memory_addr = (uint32_t)rx,
            .periph_width = DMA_PERIPHERAL_WIDTH_8BIT, .memory_width = DMA_MEMORY_WIDTH_8BIT,
            .memory_inc = DMA_MEMORY_INCREASE_ENABLE, .direction = DMA_PERIPHERAL_TO_MEMORY,
            .priority = DMA_PRIORITY_ULTRA_HIGH, .number = sizeof rx
        };
        dma_deinit(DMA0, DMA_CH1);
        dma_init(DMA0, DMA_CH1, &d);
        dma_interrupt_enable(DMA0, DMA_CH1, DMA_INT_FTF);
        d.memory_addr = (uint32_t)&dummy;
        d.memory_inc = DMA_MEMORY_INCREASE_DISABLE;
        d.direction = DMA_MEMORY_TO_PERIPHERAL;
        d.priority = DMA_PRIORITY_HIGH;
        dma_deinit(DMA0, DMA_CH2);
        dma_init(DMA0, DMA_CH2, &d);
        ulTaskNotifyTake(pdTRUE, 0);
        dma_channel_enable(DMA0, DMA_CH1);
        dma_channel_enable(DMA0, DMA_CH2);
    }
    gpio_bit_reset(GPIOA, GPIO_PIN_4);
    for (unsigned n=0; n<24; ++n) __NOP();
    SPI_DATA(SPI0) = read ? 0xe5 : 0x64;
    bool ok = wait_spi(SPI_STAT_TBE | SPI_STAT_RBNE | SPI_STAT_TRANS,
                       SPI_STAT_TBE | SPI_STAT_RBNE);
    (void)SPI_DATA(SPI0);
    if (ok && read) {
        SPI_QCTL(SPI0) = SPI_QCTL_QMOD | SPI_QCTL_QRD;
        spi_dma_enable(SPI0, SPI_DMA_RECEIVE);
        spi_dma_enable(SPI0, SPI_DMA_TRANSMIT);
        ok = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(15)) != 0;
    } else if (ok) {
        // Short writes use ten polled bytes. No RX or DMA job is left pending.
        SPI_QCTL(SPI0) = SPI_QCTL_QMOD;
        for (unsigned i=0; i<10; ++i) {
            if (!wait_spi(SPI_STAT_TBE, SPI_STAT_TBE)) { ok=false; break; }
            SPI_DATA(SPI0) = ((const uint8_t *)settings)[i];
        }
    }
    spi_dma_disable(SPI0, SPI_DMA_TRANSMIT);
    spi_dma_disable(SPI0, SPI_DMA_RECEIVE);
    dma_channel_disable(DMA0, DMA_CH2);
    dma_channel_disable(DMA0, DMA_CH1);
    ok = ok && wait_spi(SPI_STAT_TBE | SPI_STAT_TRANS, SPI_STAT_TBE);
    if (read && (SPI_STAT(SPI0) & SPI_STAT_RXORERR)) ok=false;
    // Keep QRD asserted until the FPGA has released all four pins.
    for (unsigned n=0; n<24; ++n) __NOP();
    gpio_bit_set(GPIOA, GPIO_PIN_4);
    for (unsigned n=0; n<24; ++n) __NOP();
    SPI_QCTL(SPI0) = 0;
    gpio_init(GPIOA, GPIO_MODE_IN_FLOATING, GPIO_OSPEED_50MHZ, pins);
    (void)SPI_DATA(SPI0);
    (void)SPI_STAT(SPI0);
    return ok;
}

static bool frame_ok(void)
{
    if (!(quad ? quad_transfer(NULL) : exchange(NULL, WORDS))) return false;
    if (frame[0] != 0xa55a || frame[BASE_WORDS-1] != 0x5aa5) return false;
    uint16_t sum = 0;
    for (unsigned i = 0; i < POINTS; ++i)
        sum = ((sum << 1) | (sum >> 15)) ^ frame[2+i];
    return sum == frame[BASE_WORDS-2];
}

bool fpga_read(float *samples, bool high)
{
    static unsigned failures;
    if (!frame_ok()) {
        if (quad && ++failures >= 3) {
            fallback = true;
            quad = false;
            LOG_WARN("QSPI failed 3 times, using SPI until MCU reset");
        }
        return false;
    }
    failures = 0;
    // A mode change can leave one previously captured period pending.
    if (frame[1] != high) return false;
    for (unsigned i = 0; i < POINTS; i++)
        samples[i] = (int16_t)frame[2+i] * 0.01f;
    publish();
    return true;
}

// Only interpret the optional extension if its command marker is present.
const char *fpga_id_suffix(void)
{
    static char text[26] = " JEDEC=000000";
    if ((frame[BASE_WORDS] >> 8) != 0x9f) return "";
    uint32_t id = ((uint32_t)frame[BASE_WORDS] << 16) | frame[BASE_WORDS+1];
    for (unsigned i = 0; i < 6; i++) {
        text[12-i] = "0123456789ABCDEF"[id & 15];
        id >>= 4;
    }
    strcpy(text + 13, quad ? " BUS=QSPI" : " BUS=SPI");
    return text;
}

enum { QUERY = 0x5244, STORE = 0x53ac };
typedef struct {
    uint8_t ticket, state;
    bool valid;
    uint16_t value;
} Reply;

static bool command(uint16_t op, uint16_t value, Reply *r)
{
    uint16_t tx[] = {0xc35a, op, value, (uint16_t)~value, 0x5ac3};
    if (!exchange(tx, 5) || frame[1] != 0xda7a ||
        (frame[1] ^ frame[2] ^ frame[3]) != frame[4]) return false;
    if (!identified) {
        identified = true;
        fpga_set_mode(mode);
        gpio_init(GPIOA, GPIO_MODE_OUT_PP, GPIO_OSPEED_50MHZ, GPIO_PIN_1);
    }
    quad = !fallback && (frame[2] & 0x80) != 0;
    r->ticket = frame[2] >> 8;
    r->state = frame[2] & 15;
    r->valid = (frame[2] & 16) != 0;
    r->value = frame[3];
    return true;
}

// A 4 KiB erase may take hundreds of milliseconds. Yield between polls.
static bool wait_idle(Reply *r, unsigned attempts)
{
    while (attempts--) {
        if (command(QUERY, 0, r) && r->state != 0 && r->state != 3) return true;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return false;
}

const char *fpga_load(Params *p)
{
    Reply r;
    if (!wait_idle(&r, 8)) return "NOFPGA";
    if (r.valid) {
        Params saved = {r.value >> 8, (r.value >> 4) & 1, r.value & 15};
        if (!params_valid(saved)) return "ERROR";
        *p = saved;
        return r.state == 5 ? "LOCKED" : "EXTLOAD";
    }
    if (r.state == 5) return "LOCKED";
    if (r.state != 1) return "ERROR";
    if (storage_read(p)) return "LEGACY";
    *p = DEFAULT_PARAMS;
    return "DEFAULT";
}

const char *fpga_save(Params p)
{
    Reply before, after;
    if (!wait_idle(&before, 8)) return "NOFPGA";
    if (before.state == 5) return "LOCKED";
    if (before.state == 6) return "ERROR";
    uint16_t value = (p.limit << 8) | (p.inject << 4) | p.rate;
    if (quad) {
        uint16_t tx[] = {0xc35a, STORE, value, (uint16_t)~value, 0x5ac3};
        if (!quad_transfer(tx)) return "ERROR";
    } else if (!command(STORE, value, &before)) return "ERROR";
    if (!wait_idle(&after, 50)) return "ERROR";
    if (after.state == 5) return "LOCKED";
    if (after.ticket != (uint8_t)(before.ticket+1) || after.state != 4 ||
        !after.valid || after.value != value) return "ERROR";
    return "EXTSAVED";
}
