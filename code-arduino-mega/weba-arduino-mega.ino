
//hacked together by is0-mick 2015

#include "wbus.h"
#include <LiquidCrystal.h>
LiquidCrystal lcd(8, 9, 4, 5, 6, 7);

#define		MINS_TO_RUN		15
#define		MAX_TEMP		75

#define 	XTAL				18432000
#define 	TICKS_PER_SECOND    1000
#define 	DIVIDE  			(XTAL/4/32/TICKS_PER_SECOND)

#define ON		1
#define OFF		0

#define led_circ_pump 8
#define tx_line 18 //pin for TX


#define RESPONSE_TIMEOUT	(TICKS_PER_SECOND/2)
#define ERROR_DELAY		(1*TICKS_PER_SECOND)
#define NACK_DELAY		(5*TICKS_PER_SECOND)
#define RESET_SLEEP             (10*TICKS_PER_SECOND)
#define ERROR_TMO_CHK_ADR	 250
#define ERROR_NACK		 240

#define btnRIGHT  0
#define btnUP     1
#define btnDOWN   2
#define btnLEFT   3
#define btnSELECT 4
#define btnNONE   5

int adc_key_in  = 0;
byte	rs232_dummy, rs232_byte;
byte 	bytes_count, cnt;

byte	error, tries1, tries2;

byte 	msgbuffer[15], message_data[10], message_length;
byte 	checksum_byte;

word	rx_ticks, delay_ticks, pump_check_ticks, low_beam_ticks, sleep_ticks;

long	active_time, post_active_time;
byte	start_pressed, stop_pressed;
char tbs[32];//buffer for printf
bool keepalive = false;
int statustype = 0;
unsigned long currm = millis();
unsigned long prevm = 0;

void setup() 
{
  //pinMode(13, OUTPUT);
  lcd.begin(16, 2);
  GenerateBarGraphChars();
  lcd.clear();
  Serial.begin(57600);//debug info on serial
  lcd.setCursor(0, 0);
  lcd.print("Init...");
}

void GenerateBarGraphChars() 
{
  byte charData[8];
  for (int i = 0; i < 8; i++)
  {
    for (int j = 0; j < 8; j++)
    {
      if (i + j > 6)
      {
        charData[j] = (0x1F);
      }
      else
      {
        charData[j] = (0x00);
      }
    }
    lcd.createChar(i, charData);
  }
}

unsigned char checksum(unsigned char *buf, unsigned char len)
{
  //Serial.print("length =");
  //Serial.println(len,DEC);
  unsigned char chk = 0;
  for ( ; len != 0; len--) {
    chk ^= *buf++;
  }
  //Serial.print("checksum = ");
  //Serial.println(chk,HEX);
  return chk;
}

//--------------------------------------------------------------------------------
void send_Serial_byte(byte value)
{
  Serial1.write(value);
}

//--------------------------------------------------------------------------------
byte read_Serial_byte(void)
{
  if (Serial1.available() > 0)
  {
    rs232_byte = Serial1.read();
    return 1;
  }
  return 0;
}

//--------------------------------------------------------------------------------
void msg_send(byte cmd)
{
  msgbuffer[0] = ((WBUS_CLIENT_ADDR << 4) | WBUS_HOST_ADDR);
  msgbuffer[1] = message_length + 2;
  msgbuffer[2] = cmd;
  for (cnt = 0, bytes_count = 3; cnt < message_length; cnt++, bytes_count++) msgbuffer[bytes_count] = message_data[cnt];
  // make checksum
  msgbuffer[bytes_count] = 0;//clear old checksum
  msgbuffer[bytes_count++] = checksum(msgbuffer, bytes_count);
  // Send message
  Serial.print("Sending: ");
  PrintHex8(msgbuffer, bytes_count);
  for (cnt = 0; cnt < bytes_count; cnt++) send_Serial_byte(msgbuffer[cnt]);
  Serial1.flush();
  // wait if any other transmission
  // and purge all receptions
  while (Serial1.available() > 0)
  {
    delay(1);
    byte waste = Serial1.read();
  }
}

//--------------------------------------------------------------------------------
void PrintHex8(uint8_t *data, uint8_t length) // prints 8-bit data in hex with leading zeroes
{
  for (int i = 0; i < length; i++) {
    Serial.print("0x");
    if (data[i] < 0x10) {
      Serial.print("0");
    }
    Serial.print(data[i], HEX);
    Serial.print(" ");
  }
}

//--------------------------------------------------------------------------------
byte msg_recv(byte cmd, byte skip)
{
  Serial.print("recv: ");
 message_data[0] = 0; 
	message_data[1] = 0; 
	message_data[2] = 0; 
	message_data[3] = 0; 
	message_data[4] = 0;
	message_data[5] = 0;
	message_data[6] = 0;
	message_data[7] = 0;
	message_data[8] = 0;
	message_data[9] = 0;
   Serial.print("recv: 2");
  bytes_count = 0;
  unsigned long currentMillis = millis();
  unsigned long previousMillis = currentMillis;
  do
  {
    currentMillis = millis();
    if (read_Serial_byte() != 0)
    {
      msgbuffer[bytes_count] = rs232_byte;
      bytes_count++;
      previousMillis = currentMillis;
    }
  }
  while (currentMillis - previousMillis < RESPONSE_TIMEOUT && bytes_count < sizeof(msgbuffer));
  //
  // check timeout
  if (bytes_count == 0)
  {
    // Timeout
    Serial.println("Timeout");
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("TIMEOUT!! ");
  delay(500);
  lcd.clear();
    return ERROR_TMO_CHK_ADR;
  }
  Serial.print("\nReceived: ");
  PrintHex8(msgbuffer, bytes_count);
  // check checksum
  if (checksum(msgbuffer, bytes_count) != 0)
  {
    // Checksum error
    Serial.println("Checksum error");
    return ERROR_TMO_CHK_ADR;
  }
  // check address
  if (msgbuffer[0] != ((WBUS_HOST_ADDR << 4) | WBUS_CLIENT_ADDR))
  {
    // Incorrect address
    Serial.println("Incorrect address");
    return ERROR_TMO_CHK_ADR;
  }
  // check validity
  if (msgbuffer[2] != (cmd | 0x80))
  {
    // Request was rejected...
    Serial.println("Request was rejected");
    message_length = 0;
    return ERROR_NACK;
  }
  // copy info to data
  message_length = msgbuffer[1] - 2 - skip;
  bytes_count = 3 + skip;

  for (cnt = 0; cnt < message_length; cnt++, bytes_count++)
  {
    message_data[cnt] = msgbuffer[bytes_count];

  }
  return 0;
}

//--------------------------------------------------------------------------------
//
// Send a client W-Bus request and read answer from Heater.
//
void wb_io(byte cmd, byte skip)
{
  tries2 = 0;
  do
  {
    if (tries2 != 0) delay(NACK_DELAY);
    tries1 = 0;
    do
    {
      if (tries1 != 0) delay(ERROR_DELAY);
      SendBreak(50);
      msg_send(cmd);
      // receive reply
      error = msg_recv(cmd, skip);
      tries1++;
    }
    while (tries1 < 10 && error == ERROR_TMO_CHK_ADR); // timeout, bad checksum or invalid address
    tries2++;
  }
  while (tries2 < 2 && error == ERROR_NACK); // request denied
}

void SendBreak(byte duration)
{
  Serial.println("\n**** BREAK SENT ****\n");
  Serial1.end();	          // disable Serial1 transmission
  pinMode(tx_line, OUTPUT);
  digitalWrite(tx_line, 0); // set low the tx pin
  delay(duration);	          // wait 25 ms
  digitalWrite(tx_line, 1); // set high the tx pin
  delay(duration);
  Serial1.begin(2400, SERIAL_8E1); // re-enable Serial1 transmission
  delay(25);
}

//--------------------------------------------------------------------------------
//
// Turn heater on for time minutes
//
void turnOn(byte time)
{
  message_data[0] = time;
  message_length = 1;
  wb_io(WBUS_CMD_ON_PH, 0);
  keepalive=true;
}

//--------------------------------------------------------------------------------
//
// Turn heater off
//
void turnOff(void)
{
  message_length = 0;
  wb_io(WBUS_CMD_OFF, 0);
  keepalive=false;
}

//--------------------------------------------------------------------------------
//
// keepAlive - poll the heater
//
void keepAlive()
{
  message_data[0] = WBUS_CMD_ON_PH; // polling (keep-alive)
  message_data[1] = 0;
  message_length = 2;
  wb_io(WBUS_CMD_CHK, 0);
  if (error != 0) return;
}

//--------------------------------------------------------------------------------
//
// get status 2
//
void get_status2(void)
{
  message_data[0] = QUERY_STATUS2; // status 2 - level of devices
  message_length = 1;
  wb_io(WBUS_CMD_QUERY, 1);
  if (error != 0)
  {
    return;
  }

  unsigned char  glowplug_percentage = message_data[STA2_GP] / 28;//divide by 28 to give char 0-7 for bar display
  unsigned char  fuelpump_percentage = message_data[STA2_FP] / 28;
  unsigned char  airfan_percentage = message_data[STA2_CAF] / 28;
  unsigned char  circpump_percentage = message_data[STA2_CP] / 28;

  lcd.setCursor(0, 0);
  lcd.print("PLUG ");
  lcd.write(glowplug_percentage);
  lcd.print("   FPUMP ");
  lcd.write(fuelpump_percentage);
  lcd.print("     ");
  //sprintf(tbs, "PLUG %c FPUMP %c" , glowplug_percentage,fuelpump_percentage);
  //lcd.print(tbs);
  lcd.setCursor(0, 1);
  lcd.print("FAN  ");
  lcd.write(airfan_percentage);
  lcd.print("   CPUMP ");
  lcd.write(circpump_percentage);
  lcd.print("      ");
}

//--------------------------------------------------------------------------------
//
// get status
//
void get_status(void)
{
  message_data[0] = QUERY_SENSORS; // sensors - temperature, volts, flame detection, glow plug resistance
  message_length = 1;
  wb_io(WBUS_CMD_QUERY, 1); if (error != 0) return;
  int temp =  message_data[SEN_TEMP] - 50;
  float voltage = ((message_data[SEN_VOLT] * 256) + message_data[SEN_VOLT + 1]) ;//in millivolts
  int FlameOn = message_data[SEN_FD];
  int watts = ((message_data[SEN_HE] * 256) + message_data[SEN_HE + 1]);
  int resistance = ((message_data[SEN_GPR] * 256) + message_data[SEN_GPR + 1]);

  lcd.setCursor(0, 0);
  Serial.println();
  sprintf(tbs, "%d%cC V=",  temp, 223, voltage, FlameOn); //223 = degree sign
  Serial.println(tbs);

  lcd.print(tbs);
  lcd.print(voltage / 1000);//to give volts 
  sprintf(tbs, " F=%d  " , FlameOn);
  lcd.print(tbs);
  lcd.setCursor(0, 1);
  sprintf(tbs, "Watts=%d %d%c    ", watts, resistance, 244); //244 = ohm sign
  Serial.println(tbs);
  lcd.print(tbs);
}

// read the buttons
int readLCDbuttons()
{
  adc_key_in = analogRead(0);// read the value from the sensor
  if (adc_key_in > 1000) return btnNONE; 
  if (adc_key_in < 50)   return btnRIGHT;
  if (adc_key_in < 195)  return btnUP;
  if (adc_key_in < 380)  return btnDOWN;
  if (adc_key_in < 555)  return btnLEFT;
  if (adc_key_in < 790)  return btnSELECT;
  return btnNONE;  // when all others fail, return this...
}

void loop() 
{
  currm = millis();
  if (currm - prevm > 2000)
  {
    prevm = currm;
    if (keepalive == true) keepAlive();
    switch (statustype)
    {
      case 1:
      case 2:
        get_status();
        break;
      case 3:
      case 4:
        get_status2();
        statustype = 0;
        break;
    }
    statustype++;
  }

  int lcd_key = readLCDbuttons();  // read the buttons
  switch (lcd_key)               // depending on which button was pushed, we perform an action
  {
    case btnRIGHT:
        lcd.print("NOT IMPLEMENTED      ");
        break;
    case btnLEFT:
        lcd.print("NOT IMPLEMENTED      ");
        break;
    case btnUP:      
        lcd.setCursor(0, 0);
        lcd.print("Turn On     ");
        turnOn(30);//30 mins
        break;     
    case btnDOWN:
        lcd.setCursor(0, 0);
        lcd.print("Turn Off   ");
        turnOff();
        break;
    case btnSELECT:
        lcd.print("NOT IMPLEMENTED      ");
        break;
    case btnNONE:
        break;
  }
  
}
