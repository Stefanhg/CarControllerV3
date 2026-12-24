#include "drive.h"
#include "display.h"
#include "eeprom.h"
#include "status.h"
#include "command_interface.h"
#include "pinout.h"
#include "speedometer.h"

#include <assert.h>
#include <string.h>

static uint32_t tick;
static uint32_t primask;
static const char *input;
static char output[2048];
static size_t output_length;

void test_gpio_clock_enable(void) {}
void test_clear_falling(uint16_t pin) { (void)pin; }
void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *gpio) { (void)port; (void)gpio; }
void HAL_NVIC_SetPriority(int irq, uint32_t priority, uint32_t subpriority)
{
    (void)irq;
    (void)priority;
    (void)subpriority;
}
void HAL_NVIC_EnableIRQ(int irq) { (void)irq; }
uint32_t HAL_GetTick(void) { return tick; }
uint32_t __get_PRIMASK(void) { return primask; }
void __disable_irq(void) { primask = 1U; }
void __enable_irq(void) { primask = 0U; }

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *uart)
{
    (void)uart;
    return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *uart, uint8_t *data,
                                    uint16_t size, uint32_t timeout)
{
    (void)uart;
    (void)timeout;
    assert(output_length + size < sizeof(output));
    memcpy(output + output_length, data, size);
    output_length += size;
    output[output_length] = '\0';
    return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *uart, uint8_t *data,
                                   uint16_t size, uint32_t timeout)
{
    (void)uart;
    (void)size;
    (void)timeout;
    if (*input == '\0')
    {
        return HAL_BUSY;
    }
    *data = (uint8_t)*input++;
    return HAL_OK;
}

size_t Pinout_Count(void) { return 0U; }
const PinoutInfo *Pinout_GetInfo(size_t index) { (void)index; return NULL; }
PinoutStatus Pinout_ReadAnalog(const char *name, uint16_t *value)
{
    (void)name;
    (void)value;
    return PINOUT_NOT_FOUND;
}
PinoutStatus Pinout_ReadDigital(const char *name, bool *value)
{
    (void)name;
    (void)value;
    return PINOUT_NOT_FOUND;
}
PinoutStatus Pinout_WriteDigital(const char *name, bool value)
{
    (void)name;
    (void)value;
    return PINOUT_NOT_FOUND;
}
PinoutStatus Pinout_SetMode(const char *name, PinoutMode mode)
{
    (void)name;
    (void)mode;
    return PINOUT_NOT_FOUND;
}

void Drive_Process(bool allowed) { (void)allowed; }
bool Drive_InStandby(void) { return false; }
bool Drive_ReverseBuzzerEnabled(void) { return true; }
void Drive_SetReverseBuzzer(bool enabled) { (void)enabled; }
void EEPROM_Command(char *args, void (*send)(const char *)) { (void)args; (void)send; }
const char *Display_Command(const char *cmd, const char *args)
{
    (void)cmd;
    (void)args;
    return NULL;
}
void Status_Print(void (*send)(const char *), bool include_io)
{
    send(include_io ? "full report\r\n" : "short report\r\n");
}

static void check_command(const char *command, const char *expected)
{
    input = command;
    output_length = 0U;
    output[0] = '\0';
    while (*input != '\0')
    {
        CommandInterface_Process();
    }
    assert(strcmp(output, expected) == 0);
}

int main(void)
{
    assert(CommandInterface_Init() == HAL_OK);
    Speedometer_Init();
    check_command("status\n", "\r\nfull report\r\n> ");
    check_command("faults\n", "\r\nshort report\r\n> ");
    check_command("faults clear\n", "\r\nERR usage: status or faults\r\n> ");
    check_command("speed\n", "\r\nERR speedometer sample not ready\r\n> ");
    for (unsigned i = 0; i < 10U; ++i)
    {
        HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    }
    tick = 100U;
    Speedometer_Process();
    check_command("speed\n",
                  "\r\nspeed=uncalibrated pulses=10 elapsed_ms=100\r\n> ");
    check_command("speed 10000\n",
                  "\r\nspeed=36.00 km/h pulses=10 elapsed_ms=100\r\n> ");
    check_command("speed 11000\n",
                  "\r\nspeed=32.73 km/h pulses=10 elapsed_ms=100\r\n> ");
    check_command("speed 0\n",
                  "\r\nERR pulses/km must be a positive 32-bit integer\r\n> ");
    check_command("speed -1\n",
                  "\r\nERR pulses/km must be a positive 32-bit integer\r\n> ");
    check_command("speed 4294967296\n",
                  "\r\nERR pulses/km must be a positive 32-bit integer\r\n> ");
    check_command("speed 10000 extra\n",
                  "\r\nERR usage: speed [pulses/km]\r\n> ");
    check_command("speed 4294967295\n",
                  "\r\nspeed=0.00 km/h pulses=10 elapsed_ms=100\r\n> ");
    check_command("speed 10000\n",
                  "\r\nspeed=36.00 km/h pulses=10 elapsed_ms=100\r\n> ");
    for (unsigned i = 0; i < 1200U; ++i)
    {
        HAL_GPIO_EXTI_Falling_Callback(GPIO_PIN_3);
    }
    tick = 200U;
    Speedometer_Process();
    check_command("speed 1\n", "\r\nERR speedometer value out of range\r\n> ");
    tick = 300U;
    Speedometer_Process();
    check_command("speed 10000\n",
                  "\r\nspeed=0.00 km/h pulses=0 elapsed_ms=100\r\n> ");
    return 0;
}
