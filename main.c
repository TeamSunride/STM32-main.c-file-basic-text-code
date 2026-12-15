/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "app_usbx_device.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

#define PIN_LOAD			ARM_switch_GPIO_Port, ARM_swtich_Pin
#define LED_ARM  			ARM_LED_GPIO_Port, ARM_LED_Pin
#define LED_WARN			WARN_LED_GPIO_Port, WARN_LED_Pin
#define LED_POWER			Power_LED_GPIO_Port, Power_LED_Pin
#define PIN_POWER_GOOD		Power_Good_GPIO_Port, Power_Good_Pin
#define PIN_RADIO_CS		Radio_CS_GPIO_Port, Radio_CS_Pin
#define PIN_RADIO_RESET 	Radio_NRST_GPIO_Port, Radio_NRST_Pin
#define PIN_RADIO_BUSY		Radio_INT_GPIO_Port, Radio_INT_Pin
#define PIN_RADIO_EVENT		Radio_DIO1_GPIO_Port, Radio_DIO1_Pin
#define PIN_TX_ENABLE		Radio_DIO4_GPIO_Port, Radio_DIO4_Pin
#define PIN_RX_ENABLE		Radio_DIO5_GPIO_Port, Radio_DIO5_Pin

#define KEY					0x5A
#define TX_POWER			14
#define HANDSHAKE_TIME		5000

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

#define HIGH	GPIO_PIN_SET
#define LOW		GPIO_PIN_RESET
#define millis()					HAL_GetTick()
#define delay(ms)					HAL_Delay(ms)
#define digitalWrite(pin, value)	HAL_GPIO_WritePin(pin, value)
#define digitalRead(pin)			HAL_GPIO_ReadPin(pin)

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

SPI_HandleTypeDef hspi2;

PCD_HandleTypeDef hpcd_USB_DRD_FS;

/* USER CODE BEGIN PV */
int      state = DISARMED;
uint32_t wait_start = 0;
int      channel = 0;
uint32_t channel_hz[3] = { 868100000, 868300000, 868500000 };
uint16_t voltage_mV = 0;
uint16_t current_mA = 0;
int      radio_ok = 1;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_FLASH_Init(void);
static void MX_SPI2_Init(void);
static void MX_USB_PCD_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/*Functions for Pangolin*/
/*This specific function reads from the radio confirming that it is busy*/
/*if the radio is busy it means its not ready to receive a command yet*/
void radio_wait(void)
{
	uint32_t start = millis()	;
	while(digitalRead(PIN_RADIO_BUSY) == HIGH)
	{
		/*if the radio is on for longer than 100ms it reads as faulty and flashes the led for confirmation*/
		if(millis() - start > 100)
		{
			radio_ok = 0;
			digitalWrite(LED_POWER, HIGH);
			delay(1000);
			digitalWrite(LED_POWER, LOW);
			delay(1000);
			digitalWrite(LED_POWER, HIGH);
			delay(1000);
			digitalWrite(LED_POWER, LOW);
			return;
		}

	}

}

/*This function performs the radio spi, sends and receives data*/
void radio_spi(uint8_t *tx, uint8_t *rx, int length) /*tx's data to transfer rx's memory to store the data length = how many bytes to transfer*/
{
	radio_wait();
	digitalWrite(PIN_RADIO_CS, LOW);/* for spi the device is usually selected by setting its pin to LOW*/
	HAL_SPI_TransmitReceive(&hspi2, tx, rx, length, 100);
	digitalWrite(PIN_RADIO_CS, HIGH); /*HIGH = finished communicating with you for now after transfer */
	/*Flash the WARN LED to confirm radio_spi has run*/
	delay(2000);
	digitalWrite(LED_POWER, HIGH);
	delay(1000);
	digitalWrite(LED_POWER, LOW);
}

void radio_write(uint8_t *tx, int length)
{
	/*prepares the receive buffer and then calls radio_spi() to do the actual communication.*/
	uint8_t rx[32];
	radio_spi(tx, rx, length);

}
/*
 * radio_clear_events
 * The radio raises a flag when something happens (a message arrived, a
 * message finished sending). This wipes all those flags so the radio is
 * ready to report the next event. Think of it as clearing a notification.
 */
void radio_clear_events(void)
{

	uint8_t cmd[] = { 0x02, 0xFF, 0xFF };
	radio_write(cmd, 3);

}
/*
 * radio_listen
 * Puts the radio into "listening" mode so it can receive messages.
 * It flips the antenna switch to the receiving side, then tells the radio
 * to keep listening with no time limit.
 */
void radio_listen(void)
{
	uint8_t cmd[] = { 0x82, 0xFF, 0xFF, 0xFF };
    digitalWrite(PIN_TX_ENABLE, LOW);
    digitalWrite(PIN_RX_ENABLE, HIGH);
    radio_write(cmd, 4);

}
/*
 * radio_set_packet
 * Tells the radio how long the next message will be (in bytes), plus a few
 * standard message settings. Messages we receive are 2 bytes long and the
 * status messages we send are 7 bytes long, so this is called to switch
 * between the two.
 */

void radio_set_packet (int length)
{
	uint8_t cmd[] = { 0x8C, 0x00, 0x08, 0x00, length, 0x01, 0x00 };
    radio_write(cmd, 7);

}
/*
 * radio_set_channel
 * Changes the radio to one of three frequencies (868.1, 868.3 or 868.5 MHz),
 * like changing the station on a walkie-talkie. The ground station has to
 * be on the same channel to be heard. It converts the frequency into the
 * number format the radio understands, sets it, and then starts listening
 * again.
 */
void radio_set_channel(int n)
{
    uint8_t standby[] = { 0x80, 0x00 };
    uint32_t f = (uint32_t)(channel_hz[n] * 1.048576);
    uint8_t freq[] = { 0x86, f >> 24, f >> 16, f >> 8, f };

	radio_write(standby, 2);
    radio_write(freq, 5);
    radio_listen();
}

/*
 * radio_setup
 * Gets the radio ready for use. Run this once when the board powers on.
 * It restarts the radio chip, then sends it a series of settings: radio
 * type, transmit power, how fast and how far to send, and which events
 * should alert us. At the end it picks the starting channel and begins
 * listening.
 */
void radio_setup(void)
{
    uint8_t standby[] = { 0x80, 0x00 };
    uint8_t lora[]    = { 0x8A, 0x01 };
    uint8_t calib[]   = { 0x98, 0xD7, 0xDB };
    uint8_t power1[]  = { 0x95, 0x04, 0x07, 0x00, 0x01 };
    uint8_t power2[]  = { 0x8E, TX_POWER, 0x04 };
    uint8_t buffer[]  = { 0x8F, 0x00, 0x00 };
    uint8_t speed[]   = { 0x8B, 0x09, 0x04, 0x01, 0x00 };
    uint8_t events[]  = { 0x08, 0x02, 0x43, 0x02, 0x43, 0x00, 0x00, 0x00, 0x00 };

    radio_ok = 1;
    digitalWrite(PIN_RADIO_CS, HIGH);

    digitalWrite(PIN_RADIO_RESET, LOW);
    delay(10);
    digitalWrite(PIN_RADIO_RESET, HIGH);
    delay(20);

    radio_write(standby, 2);
    radio_write(lora, 2);
    radio_write(calib, 3);
    radio_write(power1, 5);
    radio_write(power2, 3);
    radio_write(buffer, 3);
    radio_write(speed, 5);
    radio_write(events, 9);
    radio_set_packet(2);
    radio_clear_events();
    radio_set_channel(channel);
}

/*
 * radio_send
 * Sends a message over the radio.
 * It puts the radio in a resting state, loads the message into the radio's
 * memory, switches the antenna to sending, and tells it to transmit. Then
 * it waits (up to 1 second) for the radio to say "done", clears that
 * notification, and goes back to listening.
 * Messages can be at most 14 bytes long.
 */
void radio_send(uint8_t *data, int length)
{
    uint8_t standby[] = { 0x80, 0x00 };
    uint8_t cmd[16];
    uint8_t send_it[] = { 0x83, 0x00, 0x00, 0x00 };
    uint32_t start;
    int i;

    radio_write(standby, 2);
    radio_set_packet(length);

    cmd[0] = 0x0E;
    cmd[1] = 0x00;
    for (i = 0; i < length; i++)
    {
        cmd[2 + i] = data[i];
    }
    radio_write(cmd, length + 2);

    digitalWrite(PIN_RX_ENABLE, LOW);
    digitalWrite(PIN_TX_ENABLE, HIGH);
    radio_write(send_it, 4);

    start = millis();
    while (digitalRead(PIN_RADIO_EVENT) == LOW && millis() - start < 1000)
    {
    }
    radio_clear_events();
    radio_listen();
}
/*
 * radio_receive
 * Checks whether a command has arrived and, if so, returns it as a single
 * letter such as 'A' (arm), 'D' (disarm), 'C' (confirm) or 'S' (send
 * status). If nothing valid arrived it returns 0.
 *
 * It rejects a message if it is damaged, the wrong length, or doesn't start
 * with our secret code number (KEY). That way the board ignores random radio
 * noise and other people's transmissions. Only the letter after the KEY is
 * returned.
 */
char radio_receive(void)
{
    uint8_t tx[6] = { 0 };
    uint8_t rx[6] = { 0 };
    int events;
    int start;

    if (digitalRead(PIN_RADIO_EVENT) == LOW)
    {
        return 0;
    }

    tx[0] = 0x12;
    radio_spi(tx, rx, 4);
    events = (rx[2] << 8) | rx[3];
    radio_clear_events();

    if ((events & 0x0002) == 0) return 0;
    if ((events & 0x0040) != 0) return 0;

    tx[0] = 0x13;
    radio_spi(tx, rx, 4);
    if (rx[2] != 2) return 0;
    start = rx[3];

    tx[0] = 0x1E;
    tx[1] = start;
    radio_spi(tx, rx, 5);

    if (rx[3] != KEY) return 0;
    return rx[4];
}


/*
 * read_sensors
 * Measures the battery voltage and the electrical current flowing out, and
 * saves them in millivolts (voltage_mV) and milliamps (current_mA).
 *
 * The chip can only measure up to 3.3 V, so the board shrinks the battery
 * voltage down first. The "x 5" here scales the reading back up to the real
 * battery voltage. The current reading is similar: the sensor outputs about
 * 1.65 V when there is no current, so we subtract that and scale the rest.
 * If the result is below zero we call it zero.
 *
 * The numbers 5, 1650 and 20 depend on the circuit design, so check them
 * against the schematic.
 */

void read_sensors(void)
{
    uint32_t raw_voltage;
    uint32_t raw_current;
    int current_pin_mV;
    int amps_mA;

    HAL_ADC_Start(&hadc1);
    HAL_ADC_PollForConversion(&hadc1, 10);
    raw_voltage = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_PollForConversion(&hadc1, 10);
    raw_current = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);

    voltage_mV = (raw_voltage * 3300 / 4095) * 5;

    current_pin_mV = raw_current * 3300 / 4095;
    amps_mA = (current_pin_mV - 1650) * 20;
    if (amps_mA < 0)
    {
        amps_mA = 0;
    }
    current_mA = amps_mA;
}

/*
 * send_status
 * Radios a status report back to the ground station. The report is 7 bytes:
 *   1. the secret KEY
 *   2. the current state (disarmed, arming, armed, disarming)
 *   3-4. battery voltage
 *   5-6. current
 *   7. which radio channel we are on
 * Voltage and current are bigger than one byte, so each is split into a
 * "high" half and a "low" half.
 */
void send_status(void)
{
    uint8_t packet[7];

    packet[0] = KEY;
    packet[1] = state;
    packet[2] = voltage_mV >> 8;
    packet[3] = voltage_mV & 0xFF;
    packet[4] = current_mA >> 8;
    packet[5] = current_mA & 0xFF;
    packet[6] = channel;
    radio_send(packet, 7);
}

/*
 * setup
 * Runs once when the board powers on. It calibrates the measuring circuit,
 * turns on the power light, makes sure the output starts OFF (the safe
 * state), and sets up the radio.
 */

void setup(void)
{
    HAL_ADCEx_Calibration_Start(&hadc1);
    digitalWrite(LED_POWER, HIGH);
    digitalWrite(PIN_LOAD, LOW);
    radio_setup();
}


/*
 * loop
 * The main routine. It repeats forever and is the "brain" of the board.
 * Each time round it:
 *   1. checks whether a radio command has arrived
 *   2. measures voltage and current
 *   3. sends a status report if the command was 'S'
 *   4. acts on the command depending on the current state (below)
 *   5. updates the warning light
 *
 * The four states work like a safety lock:
 *
 *   DISARMED (output off)
 *     'A' = start arming, moves to ARM_PENDING.
 *     '1', '2' or '3' = change radio channel.
 *
 *   ARM_PENDING (waiting for confirmation, arm light blinks)
 *     'C' = confirmed: output switches ON and we are ARMED.
 *     No 'C' within 5 seconds = give up and go back to DISARMED.
 *
 *   ARMED (output on, arm light solid)
 *     'D' = start disarming, moves to DISARM_PENDING.
 *
 *   DISARM_PENDING (waiting for confirmation, arm light blinks)
 *     'C' = confirmed: output switches OFF and we are DISARMED.
 *     No 'C' within 5 seconds = give up and go back to ARMED.
 *
 * Whenever the state changes, a status report is sent so the operator
 * can see it worked.
 *
 * The warning light is on if the radio has failed or the power supply is
 * not good, and off when everything is fine.
 */

void loop(void)
{
    char command = radio_receive();
    read_sensors();

    if (command == 'S')
    {
        send_status();
    }

    switch (state)
    {
    case DISARMED:
        if (command == 'A')
        {
            state = ARM_PENDING;
            wait_start = millis();
            send_status();
        }
        if (command == '1' || command == '2' || command == '3')
        {
            channel = command - '1';
            radio_set_channel(channel);
            send_status();
        }
        break;

    case ARM_PENDING:
        digitalWrite(LED_ARM, (millis() / 200) % 2);
        if (command == 'C')
        {
            state = ARMED;
            digitalWrite(PIN_LOAD, HIGH);
            digitalWrite(LED_ARM, HIGH);
            send_status();
        }
        else if (command == 'A')
        {
            send_status();
        }
        else if (millis() - wait_start > HANDSHAKE_TIME)
        {
            state = DISARMED;
            digitalWrite(LED_ARM, LOW);
        }
        break;

    case ARMED:
        if (command == 'D')
        {
            state = DISARM_PENDING;
            wait_start = millis();
            send_status();
        }
        break;

    case DISARM_PENDING:
        digitalWrite(LED_ARM, (millis() / 200) % 2);
        if (command == 'C')
        {
            state = DISARMED;
            digitalWrite(PIN_LOAD, LOW);
            digitalWrite(LED_ARM, LOW);
            send_status();
        }
        else if (command == 'D')
        {
            send_status();
        }
        else if (millis() - wait_start > HANDSHAKE_TIME)
        {
            state = ARMED;
            digitalWrite(LED_ARM, HIGH);
        }
        break;
    }

    if (radio_ok == 1 && digitalRead(PIN_POWER_GOOD) == HIGH)
    {
        digitalWrite(LED_WARN, LOW);
    }
    else
    {
        digitalWrite(LED_WARN, HIGH);
    }
}







/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_FLASH_Init();
  MX_SPI2_Init();
  MX_USB_PCD_Init();
  MX_USBX_Device_Init();
  /* USER CODE BEGIN 2 */

  setup();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */


    /* USER CODE BEGIN 3 */
    loop();
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE2);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI|RCC_OSCILLATORTYPE_MSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.MSIState = RCC_MSI_ON;
  RCC_OscInitStruct.MSICalibrationValue = RCC_MSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.MSIClockRange = RCC_MSIRANGE_11;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};
  ADC_AnalogWDGConfTypeDef AnalogWDGConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Configure the global features of the ADC (Clock, Resolution, Data Alignment and number of conversion)
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV1;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.ScanConvMode = ADC_SCAN_SEQ_FIXED;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait = DISABLE;
  hadc1.Init.LowPowerAutoPowerOff = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.Overrun = ADC_OVR_DATA_PRESERVED;
  hadc1.Init.SamplingTimeCommon1 = ADC_SAMPLETIME_1CYCLE_5;
  hadc1.Init.OversamplingMode = DISABLE;
  hadc1.Init.TriggerFrequencyMode = ADC_TRIGGER_FREQ_HIGH;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_17;
  sConfig.Rank = ADC_RANK_CHANNEL_NUMBER;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_18;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_VBAT;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the WatchDogs 2
  */
  AnalogWDGConfig.WatchdogNumber = ADC_ANALOGWATCHDOG_2;
  AnalogWDGConfig.WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG;
  if (HAL_ADC_AnalogWDGConfig(&hadc1, &AnalogWDGConfig) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the WatchDogs 3
  */
  AnalogWDGConfig.WatchdogNumber = ADC_ANALOGWATCHDOG_3;
  if (HAL_ADC_AnalogWDGConfig(&hadc1, &AnalogWDGConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief FLASH Initialization Function
  * @param None
  * @retval None
  */
static void MX_FLASH_Init(void)
{

  /* USER CODE BEGIN FLASH_Init 0 */

  /* USER CODE END FLASH_Init 0 */

  /* USER CODE BEGIN FLASH_Init 1 */

  /* USER CODE END FLASH_Init 1 */
  if (HAL_FLASH_Unlock() != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_FLASH_Lock() != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN FLASH_Init 2 */

  /* USER CODE END FLASH_Init 2 */

}

/**
  * @brief SPI2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI2_Init(void)
{

  /* USER CODE BEGIN SPI2_Init 0 */

  /* USER CODE END SPI2_Init 0 */

  /* USER CODE BEGIN SPI2_Init 1 */

  /* USER CODE END SPI2_Init 1 */
  /* SPI2 parameter configuration*/
  hspi2.Instance = SPI2;
  hspi2.Init.Mode = SPI_MODE_MASTER;
  hspi2.Init.Direction = SPI_DIRECTION_2LINES;
  hspi2.Init.DataSize = SPI_DATASIZE_4BIT;
  hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi2.Init.NSS = SPI_NSS_HARD_OUTPUT;
  hspi2.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi2.Init.CRCPolynomial = 7;
  hspi2.Init.CRCLength = SPI_CRC_LENGTH_DATASIZE;
  hspi2.Init.NSSPMode = SPI_NSS_PULSE_ENABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI2_Init 2 */

  /* USER CODE END SPI2_Init 2 */

}

/**
  * @brief USB Initialization Function
  * @param None
  * @retval None
  */
static void MX_USB_PCD_Init(void)
{

  /* USER CODE BEGIN USB_Init 0 */

  /* USER CODE END USB_Init 0 */

  /* USER CODE BEGIN USB_Init 1 */

  /* USER CODE END USB_Init 1 */
  hpcd_USB_DRD_FS.Instance = USB_DRD_FS;
  hpcd_USB_DRD_FS.Init.dev_endpoints = 8;
  hpcd_USB_DRD_FS.Init.speed = USBD_FS_SPEED;
  hpcd_USB_DRD_FS.Init.phy_itface = PCD_PHY_EMBEDDED;
  hpcd_USB_DRD_FS.Init.Sof_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.low_power_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.lpm_enable = DISABLE;
  hpcd_USB_DRD_FS.Init.battery_charging_enable = DISABLE;
  if (HAL_PCD_Init(&hpcd_USB_DRD_FS) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USB_Init 2 */

  /* USER CODE END USB_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(Radio_NRST_GPIO_Port, Radio_NRST_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, ARM_LED_Pin|WARN_LED_Pin|ARM_switch_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(Power_LED_GPIO_Port, Power_LED_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : Radio_NRST_Pin */
  GPIO_InitStruct.Pin = Radio_NRST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(Radio_NRST_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : Radio_DIO5_Pin Radio_DIO4_Pin */
  GPIO_InitStruct.Pin = Radio_DIO5_Pin|Radio_DIO4_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : ARM_LED_Pin WARN_LED_Pin ARM_switch_Pin */
  GPIO_InitStruct.Pin = ARM_LED_Pin|WARN_LED_Pin|ARM_switch_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : Radio_DIO1_Pin Radio_DIO2_Pin Radio_DIO3_Pin Radio_INT_Pin */
  GPIO_InitStruct.Pin = Radio_DIO1_Pin|Radio_DIO2_Pin|Radio_DIO3_Pin|Radio_INT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : VBUS_Sense_Pin Power_Good_Pin */
  GPIO_InitStruct.Pin = VBUS_Sense_Pin|Power_Good_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : Power_LED_Pin */
  GPIO_InitStruct.Pin = Power_LED_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(Power_LED_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
