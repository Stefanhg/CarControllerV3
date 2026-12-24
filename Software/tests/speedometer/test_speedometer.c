#include "../../src/direction.h"
#include "../../src/speedometer.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

static uint32_t tick;
static uint32_t primask;
static unsigned configured;
static unsigned cleared;
static unsigned irq_enabled;
static uint16_t handled_pin;

void EXTI2_3_IRQHandler(void);
void SysTick_Handler(void);

void test_gpio_clock_enable(void) {}
void test_clear_falling(uint16_t pin)
{
    assert(pin == GPIO_PIN_3);
    ++cleared;
}
void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *gpio)
{
    assert(port == GPIOA);
    assert(gpio->Pin == GPIO_PIN_3);
    assert(gpio->Mode == GPIO_MODE_IT_FALLING);
    assert(gpio->Pull == GPIO_NOPULL);
    ++configured;
}
void HAL_NVIC_SetPriority(int irq, uint32_t priority, uint32_t subpriority)
{
    assert(irq == EXTI2_3_IRQn);
    assert(priority == 2U && subpriority == 0U);
}
void HAL_NVIC_EnableIRQ(int irq)
{
    assert(irq == EXTI2_3_IRQn);
    assert(configured && cleared);
    ++irq_enabled;
}
uint32_t HAL_GetTick(void) { return tick; }
void HAL_IncTick(void) { ++tick; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin)
{
    handled_pin = pin;
    HAL_GPIO_EXTI_Falling_Callback(pin);
}
uint32_t __get_PRIMASK(void) { return primask; }
void __disable_irq(void) { primask = 1U; }
void __enable_irq(void) { primask = 0U; }

int main(void)
{
    SpeedometerSample sample;
    float speed;

    tick = UINT32_MAX - 49U;
    Speedometer_Init();
    assert(configured == 1U && cleared == 1U && irq_enabled == 1U);
    assert(Speedometer_Read(NULL) == HAL_ERROR);
    assert(Speedometer_Read(&sample) == HAL_BUSY);
    assert(Speedometer_GetLatest(NULL) == HAL_ERROR);
    Speedometer_Process();
    assert(Speedometer_GetLatest(&sample) == HAL_BUSY);

    HAL_GPIO_EXTI_Falling_Callback(1U);
    HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_12);
    for (unsigned i = 0; i < 10U; ++i)
    {
        EXTI2_3_IRQHandler();
    }
    assert(handled_pin == GPIO_PIN_3);
    tick += 99U;
    Speedometer_Process();
    assert(Speedometer_GetLatest(&sample) == HAL_BUSY);
    ++tick;
    Speedometer_Process();
    assert(Speedometer_GetLatest(&sample) == HAL_OK);
    assert(sample.pulses == 10U && sample.elapsed_ms == 100U);
    assert(Speedometer_Read(&sample) == HAL_OK);
    assert(sample.pulses == 10U && sample.elapsed_ms == 100U);
    assert(Speedometer_ToKmh(&sample, 10000U, &speed) == HAL_OK);
    assert(speed > 35.99f && speed < 36.01f);

    for (unsigned i = 0; i < 20U; ++i)
    {
        HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    }
    tick += 250U;
    Speedometer_Process();
    assert(Speedometer_GetLatest(&sample) == HAL_OK);
    assert(sample.pulses == 20U && sample.elapsed_ms == 250U);
    assert(Speedometer_Read(&sample) == HAL_OK);
    assert(sample.pulses == 20U && sample.elapsed_ms == 250U);
    assert(Speedometer_ToKmh(&sample, 10000U, &speed) == HAL_OK);
    assert(speed > 28.79f && speed < 28.81f);

    assert(Speedometer_ToKmh(&sample, 0U, &speed) == HAL_ERROR);
    assert(Speedometer_ToKmh(NULL, 10000U, &speed) == HAL_ERROR);
    assert(Speedometer_ToKmh(&sample, 10000U, NULL) == HAL_ERROR);
    sample.elapsed_ms = 0U;
    assert(Speedometer_ToKmh(&sample, 10000U, &speed) == HAL_ERROR);

    HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    assert(Speedometer_Read(&sample) == HAL_BUSY);
    SysTick_Handler();
    primask = 1U;
    assert(Speedometer_Read(&sample) == HAL_OK);
    assert(primask == 1U);
    assert(sample.pulses == 1U && sample.elapsed_ms == 1U);

    primask = 0U;
    tick += 100U;
    Speedometer_Process();
    assert(Speedometer_GetLatest(&sample) == HAL_OK);
    assert(sample.pulses == 1U && sample.elapsed_ms == 101U);
    assert(Speedometer_GetLatest(&sample) == HAL_OK);
    assert(sample.pulses == 1U && sample.elapsed_ms == 101U);
    assert(Speedometer_Read(&sample) == HAL_OK);
    assert(primask == 0U);
    assert(sample.pulses == 0U && sample.elapsed_ms == 100U);
    assert(Speedometer_ToKmh(&sample, 10000U, &speed) == HAL_OK);
    assert(speed == 0.0f);
    Speedometer_Init();
    for (unsigned i = 0; i < 15; ++i)
    {
        tick += 71;
        Speedometer_Process();
        assert(!Speedometer_WindowReady());
        assert(!Speedometer_AllowsDirectionChange());
    }
    for (unsigned i = 0; i < 47; ++i)
        HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    tick += 71;
    Speedometer_Process();
    assert(Speedometer_WindowReady());
    assert(Speedometer_AllowsDirectionChange());
    HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    for (unsigned i = 0; i < 15; ++i)
    {
        tick += 71;
        Speedometer_Process();
        assert(!Speedometer_AllowsDirectionChange());
    }
    tick += 71;
    Speedometer_Process();
    assert(Speedometer_AllowsDirectionChange());

    for (unsigned state = 0; state < 2; ++state)
    {
        // Raw PB12, PB4 levels. Both high is idle.
        assert(!Direction_Next(true, true, true, state));
        assert(!Direction_Next(true, false, false, state));
        assert(!Direction_Next(true, false, true, state));
        assert(Direction_Next(false, false, true, state));
        assert(!Direction_Next(false, true, true, state));
        assert(Direction_Next(false, true, false, state) == state);
        assert(Direction_Next(false, false, false, state) == state);
    }
    return 0;
}
