#include "stm32f1xx_hal.h"
#include "current_sensor.h"

#define INA219_I2C_ADDRESS (0x40U << 1)
#define INA219_REG_CONFIG 0x00U
#define INA219_REG_SHUNT_VOLTAGE 0x01U
#define INA219_REG_BUS_VOLTAGE 0x02U
/* Config: 32 V range, gain /8, continuous shunt+bus.
   Shunt ADC (SADC, bits 6..3) = 1111: 128 samples averaged per reading (68 ms),
   so the 20 kHz PWM ripple on the motor lead averages out.
   Bus ADC (BADC, bits 10..7) = 0011: single 12-bit sample (default).
   Was 0x399F (no averaging). 0x39F7 = 64 samples, 0x3FFF = bus averaged too. */
#define INA219_CONFIG_32V_CONTINUOUS 0x39FFU
/* Same, but SADC = 1011: 8 samples averaged (4.26 ms). Used while the current
   controller runs, so the loop does not have to wait 68 ms for a reading. */
#define INA219_CONFIG_32V_FAST 0x39DFU
#define INA219_SHUNT_RESISTANCE_OHMS 0.1f
#define INA219_SHUNT_VOLTAGE_LSB_VOLTS 10.0e-6f
#define INA219_BUS_VOLTAGE_LSB_VOLTS 4.0e-3f

static I2C_HandleTypeDef hi2c1;

bool current_sensor_init(void) {
    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000; //100kHz
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    // Initialize the current sensor hardware here
    // Return true if initialization is successful, false otherwise
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        return false;
    }

    uint8_t config_bytes[2] = {
        (uint8_t)(INA219_CONFIG_32V_CONTINUOUS >> 8),
        (uint8_t)INA219_CONFIG_32V_CONTINUOUS
    };
    if (HAL_I2C_Mem_Write(&hi2c1,
                          INA219_I2C_ADDRESS,
                          INA219_REG_CONFIG,
                          I2C_MEMADD_SIZE_8BIT,
                          config_bytes,
                          sizeof(config_bytes),
                          100U) != HAL_OK) {
        return false;
    }

    return true;
}

bool current_sensor_set_fast(bool fast) {
    const uint16_t config = fast ? INA219_CONFIG_32V_FAST : INA219_CONFIG_32V_CONTINUOUS;
    uint8_t config_bytes[2] = { (uint8_t)(config >> 8), (uint8_t)config };
    return HAL_I2C_Mem_Write(&hi2c1,
                             INA219_I2C_ADDRESS,
                             INA219_REG_CONFIG,
                             I2C_MEMADD_SIZE_8BIT,
                             config_bytes,
                             sizeof(config_bytes),
                             100U) == HAL_OK;
}

bool current_sensor_read_current(float *current) {
    if (current == NULL) {
        return false;
    }

    uint8_t shunt_voltage_bytes[2];
    if (HAL_I2C_Mem_Read(&hi2c1,
                         INA219_I2C_ADDRESS,
                         INA219_REG_SHUNT_VOLTAGE,
                         I2C_MEMADD_SIZE_8BIT,
                         shunt_voltage_bytes,
                         sizeof(shunt_voltage_bytes),
                         100U) != HAL_OK) {
        return false;
    }

    uint16_t raw_shunt_voltage =
        ((uint16_t)shunt_voltage_bytes[0] << 8) | shunt_voltage_bytes[1];
    int32_t signed_shunt_voltage = raw_shunt_voltage;
    if ((raw_shunt_voltage & 0x8000U) != 0U) {
        signed_shunt_voltage -= 0x10000;
    }

    *current = ((float)signed_shunt_voltage * INA219_SHUNT_VOLTAGE_LSB_VOLTS) /
               INA219_SHUNT_RESISTANCE_OHMS;
    return true;
}

bool current_sensor_read(float *current, float *bus_voltage) {
    if (current == NULL || bus_voltage == NULL) {
        return false;
    }

    uint8_t shunt_voltage_bytes[2];
    if (HAL_I2C_Mem_Read(&hi2c1,
                         INA219_I2C_ADDRESS,
                         INA219_REG_SHUNT_VOLTAGE,
                         I2C_MEMADD_SIZE_8BIT,
                         shunt_voltage_bytes,
                         sizeof(shunt_voltage_bytes),
                         100U) != HAL_OK) {
        return false;
    }

    uint8_t bus_voltage_bytes[2];
    if (HAL_I2C_Mem_Read(&hi2c1,
                         INA219_I2C_ADDRESS,
                         INA219_REG_BUS_VOLTAGE,
                         I2C_MEMADD_SIZE_8BIT,
                         bus_voltage_bytes,
                         sizeof(bus_voltage_bytes),
                         100U) != HAL_OK) {
        return false;
    }

    uint16_t raw_shunt_voltage =
        ((uint16_t)shunt_voltage_bytes[0] << 8) | shunt_voltage_bytes[1];
    int32_t signed_shunt_voltage = raw_shunt_voltage;
    if ((raw_shunt_voltage & 0x8000U) != 0U) {
        signed_shunt_voltage -= 0x10000;
    }

    *current = ((float)signed_shunt_voltage * INA219_SHUNT_VOLTAGE_LSB_VOLTS) /
               INA219_SHUNT_RESISTANCE_OHMS;

    uint16_t raw_bus_voltage =
        ((uint16_t)bus_voltage_bytes[0] << 8) | bus_voltage_bytes[1];
    *bus_voltage = (float)(raw_bus_voltage >> 3) * INA219_BUS_VOLTAGE_LSB_VOLTS;

    return true;
}


void HAL_I2C_MspInit(I2C_HandleTypeDef *hi2c) {
    if (hi2c->Instance == I2C1) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_I2C1_CLK_ENABLE();

        GPIO_InitTypeDef GPIO_InitStruct = {0};
        GPIO_InitStruct.Pin = GPIO_PIN_6 | GPIO_PIN_7;
        GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
        GPIO_InitStruct.Pull = GPIO_NOPULL;
        GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;

        HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
    }
}