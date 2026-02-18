#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <Adafruit_SSD1306.h>

/* ================= CONFIG ================= */
#define DHTPIN 4
#define DHTTYPE DHT22
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

/* ================= OBJECT ================= */
Adafruit_MPU6050 mpu_acc;    // MPU6050 ตัวที่ 1 (Accel)
Adafruit_MPU6050 mpu_gyro;   // MPU6050 ตัวที่ 2 (Gyro)
DHT dht(DHTPIN, DHTTYPE);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

/* ================= STRUCT (Mailbox) ================= */
typedef struct {
  float ax, ay, az;
} accel_msg_t;

typedef struct {
  float gx, gy, gz;
} gyro_msg_t;

typedef struct {
  float temp, hum;
} temp_msg_t;

/* ================= RTOS OBJECT ================= */
QueueHandle_t accelMailbox;
QueueHandle_t gyroMailbox;
QueueHandle_t tempMailbox;

SemaphoreHandle_t i2cMutex;   

/* ================= TASK: ACCEL ================= */
void accel_task(void *pvParameters) {
  accel_msg_t msg;
  sensors_event_t a, g, t;

  while (1) {
    xSemaphoreTake(i2cMutex, portMAX_DELAY);
    mpu_acc.getEvent(&a, &g, &t);
    xSemaphoreGive(i2cMutex);

    msg.ax = a.acceleration.x;
    msg.ay = a.acceleration.y;
    msg.az = a.acceleration.z;

    xQueueOverwrite(accelMailbox, &msg);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

/* ================= TASK: GYRO ================= */
void rotation_task(void *pvParameters) {
  gyro_msg_t msg;
  sensors_event_t a, g, t;

  while (1) {
    xSemaphoreTake(i2cMutex, portMAX_DELAY);
    mpu_gyro.getEvent(&a, &g, &t);
    xSemaphoreGive(i2cMutex);

    msg.gx = g.gyro.x;
    msg.gy = g.gyro.y;
    msg.gz = g.gyro.z;

    xQueueOverwrite(gyroMailbox, &msg);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

/* ================= TASK: DHT22 ================= */
void temp_task(void *pvParameters) {
  temp_msg_t msg;

  while (1) {
    msg.temp = dht.readTemperature();
    msg.hum  = dht.readHumidity();

    xQueueOverwrite(tempMailbox, &msg);
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

/* ================= TASK: DISPLAY ================= */
void display_task(void *pvParameters) {
  accel_msg_t acc;
  gyro_msg_t gyro;
  temp_msg_t temp;

  while (1) {

    /* รอรับค่าล่าสุด */
    xQueueReceive(accelMailbox, &acc, portMAX_DELAY);
    xQueueReceive(gyroMailbox, &gyro, portMAX_DELAY);
    xQueueReceive(tempMailbox, &temp, portMAX_DELAY);

    /* -------- Serial Monitor -------- */
    Serial.println();
    Serial.println("========= SENSOR DATA =========");
    
    Serial.printf(
      "ACC  : %6.2f  %6.2f  %6.2f (m/s2)\n"
      "GYRO : %6.2f  %6.2f  %6.2f (rad/s)\n"
      "TEMP : %6.2f C\n"
      "HUM  : %6.2f %%\n",
      acc.ax, acc.ay, acc.az,
      gyro.gx, gyro.gy, gyro.gz,
      temp.temp,
      temp.hum
    );
    
    Serial.println("==============================");
    
    /* -------- OLED -------- */
    xSemaphoreTake(i2cMutex, portMAX_DELAY);

    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(WHITE);

    display.setCursor(0, 0);
    display.printf("ACC: %.1f %.1f %.1f\n", acc.ax, acc.ay, acc.az);
    display.printf("GYR: %.1f %.1f %.1f\n", gyro.gx, gyro.gy, gyro.gz);
    display.printf("T: %.1fC\nH: %.1f%%", temp.temp, temp.hum);

    display.display();

    xSemaphoreGive(i2cMutex);

    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}


/* ================= SETUP ================= */
void setup() {
  Serial.begin(115200);

  Wire.begin(21, 22);          
  Wire.setClock(100000);      

  dht.begin();

  mpu_acc.begin(0x68);         // MPU6050 ตัวที่ 1
  mpu_gyro.begin(0x69);        // MPU6050 ตัวที่ 2

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();

  /* -------- RTOS OBJECT -------- */
  accelMailbox = xQueueCreate(1, sizeof(accel_msg_t));
  gyroMailbox  = xQueueCreate(1, sizeof(gyro_msg_t));
  tempMailbox  = xQueueCreate(1, sizeof(temp_msg_t));

  i2cMutex = xSemaphoreCreateMutex();

  /* -------- TASK CREATE -------- */
  xTaskCreate(accel_task, "accel_task", 4096, NULL, 2, NULL);
  xTaskCreate(rotation_task, "rotation_task", 4096, NULL, 2, NULL);
  xTaskCreate(temp_task, "temp_task", 4096, NULL, 1, NULL);
  xTaskCreate(display_task, "display_task", 4096, NULL, 1, NULL);

  Serial.setTxBufferSize(1024);

}

void loop() {

}
