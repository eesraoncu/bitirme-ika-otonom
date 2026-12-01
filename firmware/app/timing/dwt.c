/* Ölçüm sözleşmesinin (timing/timing.h) kartta yerine getirilmesi: DWT çevrim
 * sayacı ve PA8 ölçüm pini.
 *
 * DWT (Data Watchpoint and Trace), Cortex-M4 çekirdeğinin içindeki hata
 * ayıklama birimidir. İçindeki CYCCNT yazmacı her çekirdek saat çevriminde
 * 1 artar: 170 MHz'de bir çevrim 5,9 ns. 32 bit olduğu için 2^32 çevrimde
 * (~25 s) başa döner.
 *
 * Hata ayıklayıcı bağlı olmasa da çalışır, ama önce açılması gerekir. */
#include "timing/timing.h"

#include "main.h"   /* CMSIS (DWT, CoreDebug), TIMING_Pin, TIMING_GPIO_Port (CubeMX) */

void timing_init(void)
{
    /* TRCENA, DWT ve ITM birimlerinin saatini açar. Kapalıyken DWT
     * yazmaçlarına yazılan değer tutmaz (ARMv7-M kılavuzu, DEMCR). */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t timing_cycles(void)
{
    return DWT->CYCCNT;
}

/* BSRR tek bir yazmayla pini değiştirir: okuma-değiştirme-yazma yok, kesme
 * araya girse de diğer pinler bozulmaz. Üst 16 bit sıfırlar, alt 16 bit kurar. */
void timing_pin_high(void)
{
    TIMING_GPIO_Port->BSRR = TIMING_Pin;
}

void timing_pin_low(void)
{
    TIMING_GPIO_Port->BSRR = (uint32_t)TIMING_Pin << 16;
}
