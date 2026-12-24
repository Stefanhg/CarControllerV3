#include "status.h"
#include "eeprom.h"
#include "drive.h"
#include "display.h"
#include "command_interface.h"

#include "pinout.h"
#include "speedometer.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define COMMAND_BAUD_RATE 115200U
#define COMMAND_LINE_SIZE 96U

static UART_HandleTypeDef uart;
static char line[COMMAND_LINE_SIZE];
static size_t line_length;
static bool line_overflow;
static bool receive_error;
static bool ignore_lf;

static void transmit_text(const char *text)
{
    (void)HAL_UART_Transmit(&uart, (uint8_t *)text, (uint16_t)strlen(text),
                            HAL_MAX_DELAY);
}

static void send_status_line(const char *text)
{
    transmit_text(text);
    // Keep servicing the ignition, charger and direction during a long report.
    Speedometer_Process();
    Drive_Process(Speedometer_AllowsDirectionChange());
}

static void print_prompt(void)
{
    transmit_text("> ");
}

static void print_pin_list(void)
{
    for (size_t i = 0; i < Pinout_Count(); ++i)
    {
        const PinoutInfo *info = Pinout_GetInfo(i);
        const char *kind;
        switch (info->kind)
        {
        case PINOUT_DIGITAL_INPUT:
            kind = "digital input";
            break;
        case PINOUT_DIGITAL_OUTPUT:
            kind = "digital output";
            break;
        case PINOUT_CONFIGURABLE:
            kind = "configurable";
            break;
        case PINOUT_ANALOG_INPUT:
            kind = "analog input";
            break;
        case PINOUT_PWM_OUTPUT:
            kind = "PWM output";
            break;
        default:
            kind = "unknown";
            break;
        }

        char output[64];
        (void)snprintf(output, sizeof(output), "%-26s %s\r\n", info->name, kind);
        transmit_text(output);
    }
}

static void report_pinout_status(PinoutStatus status)
{
    switch (status)
    {
    case PINOUT_NOT_FOUND:
        transmit_text("ERR unknown pin\r\n");
        break;
    case PINOUT_WRONG_MODE:
        transmit_text("ERR pin does not support that operation/mode\r\n");
        break;
    case PINOUT_HARDWARE_ERROR:
        transmit_text("ERR peripheral operation failed\r\n");
        break;
    case PINOUT_OK:
    default:
        break;
    }
}

static void command_help(void)
{
    transmit_text("Commands:\r\n"
                  "  status               car overview, faults and I/O snapshot\r\n"
                  "  faults               drive blockers and faults only\r\n"
                  "  help                 show commands\r\n"
                  "  eeprom sync status|from_cc|from_display  compare or select source\r\n"
                  "  eeprom read|write [cc|display] <hex addr> [count|AA,BB]\r\n"
                  "  display [demo|live <pulses/km>|refresh]  panel status or control\r\n"
                  "  S50 E1 T6789 B75 O12345 C2,3 C0,2 x X  panel commands, one per line\r\n"
                  "  buzzer reverse [on|off]  query or set reverse warning until reset\r\n"
                  "  standby              show charger interlock state\r\n"
                  "  list                 show available pin names\r\n"
                  "  read <pin>           read digital level or raw ADC count\r\n"
                  "  speed [pulses/km]    read speedometer sample\r\n"
                  "  write <pin> <0|1>    set an output pin\r\n"
                  "  mode <pin> <in|out>  set a configurable pin mode\r\n");
}

static void command_speed(char *arguments)
{
    char *save = NULL;
    char *calibration = strtok_r(arguments, " \t", &save);
    char *extra = strtok_r(NULL, " \t", &save);
    uint32_t pulses_per_km = 0U;

    if (extra != NULL)
    {
        transmit_text("ERR usage: speed [pulses/km]\r\n");
        return;
    }
    if (calibration != NULL)
    {
        for (const char *digit = calibration; *digit != '\0'; ++digit)
        {
            if (*digit < '0' || *digit > '9' ||
                pulses_per_km > (UINT32_MAX - (uint32_t)(*digit - '0')) / 10U)
            {
                transmit_text("ERR pulses/km must be a positive 32-bit integer\r\n");
                return;
            }
            pulses_per_km = pulses_per_km * 10U + (uint32_t)(*digit - '0');
        }
        if (pulses_per_km == 0U)
        {
            transmit_text("ERR pulses/km must be a positive 32-bit integer\r\n");
            return;
        }
    }

    SpeedometerSample sample;
    if (Speedometer_GetLatest(&sample) != HAL_OK)
    {
        transmit_text("ERR speedometer sample not ready\r\n");
        return;
    }

    char output[128];
    if (calibration == NULL)
    {
        (void)snprintf(output, sizeof(output),
                       "speed=uncalibrated pulses=%lu elapsed_ms=%lu\r\n",
                       (unsigned long)sample.pulses, (unsigned long)sample.elapsed_ms);
    }
    else
    {
        float speed_kmh;
        if (Speedometer_ToKmh(&sample, pulses_per_km, &speed_kmh) != HAL_OK)
        {
            transmit_text("ERR speedometer conversion failed\r\n");
            return;
        }
        if (speed_kmh >= 42949672.0f)
        {
            transmit_text("ERR speedometer value out of range\r\n");
            return;
        }
        uint32_t hundredths = (uint32_t)(speed_kmh * 100.0f + 0.5f);
        (void)snprintf(output, sizeof(output),
                       "speed=%lu.%02lu km/h pulses=%lu elapsed_ms=%lu\r\n",
                       (unsigned long)(hundredths / 100U),
                       (unsigned long)(hundredths % 100U),
                       (unsigned long)sample.pulses, (unsigned long)sample.elapsed_ms);
    }
    transmit_text(output);
}

static void command_read(char *arguments)
{
    char *save = NULL;
    char *name = strtok_r(arguments, " \t", &save);
    char *extra = strtok_r(NULL, " \t", &save);
    if (name == NULL || extra != NULL)
    {
        transmit_text("ERR usage: read <pin>\r\n");
        return;
    }

    char output[64];
    uint16_t analog;
    bool digital;
    PinoutStatus status = Pinout_ReadAnalog(name, &analog);
    if (status == PINOUT_OK)
    {
        (void)snprintf(output, sizeof(output), "%s=%u\r\n", name, analog);
        transmit_text(output);
        return;
    }
    if (status != PINOUT_WRONG_MODE)
    {
        report_pinout_status(status);
        return;
    }

    status = Pinout_ReadDigital(name, &digital);
    if (status != PINOUT_OK)
    {
        report_pinout_status(status);
        return;
    }
    (void)snprintf(output, sizeof(output), "%s=%u\r\n", name, digital ? 1U : 0U);
    transmit_text(output);
}

static void command_write(char *arguments)
{
    char *save = NULL;
    char *name = strtok_r(arguments, " \t", &save);
    char *value = strtok_r(NULL, " \t", &save);
    char *extra = strtok_r(NULL, " \t", &save);
    if (name == NULL || value == NULL || extra != NULL ||
        (strcmp(value, "0") != 0 && strcmp(value, "1") != 0))
    {
        transmit_text("ERR usage: write <pin> <0|1>\r\n");
        return;
    }

    PinoutStatus status = Pinout_WriteDigital(name, value[0] == '1');
    if (status == PINOUT_OK)
    {
        transmit_text("OK\r\n");
    }
    else
    {
        report_pinout_status(status);
    }
}

static void command_mode(char *arguments)
{
    char *save = NULL;
    char *name = strtok_r(arguments, " \t", &save);
    char *mode = strtok_r(NULL, " \t", &save);
    char *extra = strtok_r(NULL, " \t", &save);
    if (name == NULL || mode == NULL || extra != NULL ||
        (strcmp(mode, "in") != 0 && strcmp(mode, "out") != 0))
    {
        transmit_text("ERR usage: mode <pin> <in|out>\r\n");
        return;
    }

    PinoutMode pin_mode = (strcmp(mode, "out") == 0)
                              ? PINOUT_MODE_OUTPUT
                              : PINOUT_MODE_INPUT;
    PinoutStatus status = Pinout_SetMode(name, pin_mode);
    if (status == PINOUT_OK)
    {
        transmit_text("OK\r\n");
    }
    else
    {
        report_pinout_status(status);
    }
}

static void process_command(char *input)
{
    char *save = NULL;
    char *command = strtok_r(input, " \t", &save);
    char *arguments = save;
    if (command == NULL)
    {
        return;
    }

    if (strcmp(command, "help") == 0)
    {
        command_help();
    }
    else if (!strcmp(command, "status") || !strcmp(command, "faults"))
    {
        if (strtok_r(NULL, " \t", &save))
            transmit_text("ERR usage: status or faults\r\n");
        else
            Status_Print(send_status_line, !strcmp(command, "status"));
    }
    else if (strcmp(command, "eeprom") == 0)
    {
        EEPROM_Command(arguments, transmit_text);
    }
    else if (strcmp(command, "buzzer") == 0)
    {
        char *mode = strtok_r(NULL, " \t", &save);
        char *value = strtok_r(NULL, " \t", &save);
        if (!mode || strcmp(mode, "reverse") != 0 ||
            (value && strcmp(value, "on") != 0 && strcmp(value, "off") != 0) ||
            strtok_r(NULL, " \t", &save))
        {
            transmit_text("ERR usage: buzzer reverse [on|off]\r\n");
            return;
        }
        if (value)
            Drive_SetReverseBuzzer(strcmp(value, "on") == 0);
        transmit_text(Drive_ReverseBuzzerEnabled() ? "buzzer reverse=on\r\n"
                                                  : "buzzer reverse=off\r\n");
    }
    else if (strcmp(command, "standby") == 0)
    {
        transmit_text(Drive_InStandby() ? "standby=1\r\n" : "standby=0\r\n");
    }
    else if (strcmp(command, "list") == 0)
    {
        print_pin_list();
    }
    else if (strcmp(command, "read") == 0)
    {
        command_read(arguments);
    }
    else if (strcmp(command, "speed") == 0)
    {
        command_speed(arguments);
    }
    else if (strcmp(command, "write") == 0)
    {
        command_write(arguments);
    }
    else if (strcmp(command, "mode") == 0)
    {
        command_mode(arguments);
    }
    else
    {
        const char *response = Display_Command(command, arguments);
        transmit_text(response ? response : "ERR unknown command; type help\r\n");
    }
}

static void finish_line(void)
{
    transmit_text("\r\n");
    if (receive_error)
    {
        transmit_text("ERR UART receive error; command discarded\r\n");
    }
    else if (line_overflow)
    {
        transmit_text("ERR command too long\r\n");
    }
    else
    {
        line[line_length] = '\0';
        process_command(line);
    }

    line_length = 0U;
    line_overflow = false;
    receive_error = false;
    print_prompt();
}

HAL_StatusTypeDef CommandInterface_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF0_USART1;
    HAL_GPIO_Init(GPIOB, &gpio);

    uart.Instance = USART1;
    uart.Init.BaudRate = COMMAND_BAUD_RATE;
    uart.Init.WordLength = UART_WORDLENGTH_8B;
    uart.Init.StopBits = UART_STOPBITS_1;
    uart.Init.Parity = UART_PARITY_NONE;
    uart.Init.Mode = UART_MODE_TX_RX;
    uart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    uart.Init.OverSampling = UART_OVERSAMPLING_16;
    uart.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    uart.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    uart.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    HAL_StatusTypeDef status = HAL_UART_Init(&uart);
    if (status != HAL_OK)
    {
        return status;
    }

    transmit_text("\r\nCarControllerV3 STM32C092 command interface\r\n"
                  "115200 baud, 8-N-1. Type help.\r\n");
    print_prompt();
    return HAL_OK;
}

void CommandInterface_Process(void)
{
    uint8_t byte;
    if (__HAL_UART_GET_FLAG(&uart, UART_FLAG_ORE) ||
        __HAL_UART_GET_FLAG(&uart, UART_FLAG_FE) ||
        __HAL_UART_GET_FLAG(&uart, UART_FLAG_NE))
    {
        __HAL_UART_CLEAR_FLAG(&uart, UART_CLEAR_OREF | UART_CLEAR_FEF | UART_CLEAR_NEF);
        receive_error = true;
    }

    if (HAL_UART_Receive(&uart, &byte, 1U, 0U) != HAL_OK)
    {
        return;
    }

    if (ignore_lf)
    {
        ignore_lf = false;
        if (byte == '\n')
        {
            return;
        }
    }

    if (byte == '\r' || byte == '\n')
    {
        ignore_lf = (byte == '\r');
        finish_line();
        return;
    }

    if (byte == '\b' || byte == 0x7fU)
    {
        if (line_length > 0U && !line_overflow && !receive_error)
        {
            --line_length;
        }
        return;
    }

    if (byte < 0x20U || byte > 0x7eU || line_overflow || receive_error)
    {
        return;
    }

    if (line_length + 1U >= sizeof(line))
    {
        line_overflow = true;
        return;
    }

    line[line_length++] = (char)byte;
}
