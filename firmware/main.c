#include <REGX52.H>
#include <intrins.h>

// ========== 引脚定义 ==========
sbit SCL1 = P3^5;   // PCA9685模块1时钟线
sbit SDA1 = P3^4;   // PCA9685模块1数据线
sbit SCL2 = P3^7;   // PCA9685模块2时钟线
sbit SDA2 = P3^6;   // PCA9685模块2数据线

sbit CLK = P1^0;    // DS1302时钟线
sbit DAT = P1^1;    // DS1302数据线
sbit RST = P1^2;    // DS1302复位线

// ========== 常量定义 ==========
#define SERVO_OFF_0  102    // 舵机关闭位置0（对应0度）
#define SERVO_ON     307    // 舵机开启位置（对应90度，显示位置）
#define SERVO_OFF_1  512    // 舵机关闭位置1（对应180度）

// 倒计时预设时间（秒）
#define COUNTDOWN_1MIN     60     // 1分钟
#define COUNTDOWN_10MIN    600    // 10分钟
#define COUNTDOWN_1HOUR    3600   // 1小时

// ========== 全局变量 ==========
unsigned char voice_cmd = 0;     // 语音指令
bit cmd_received = 0;           // 指令接收标志
bit uart_line_ready = 0;        // 串口文本命令接收完成标志
unsigned char uart_rx_index = 0;
unsigned char uart_rx_buffer[32];

// 系统状态
bit system_active = 1;          // 系统活动状态
bit uart_test_display_lock = 0; // 串口测试显示锁定标志
unsigned char display_mode = 0; // 0=时间,1=分钟,2=日期,3=倒计时,4=定时器

// 时间变量
unsigned char current_hour = 0;
unsigned char current_minute = 0;
unsigned char current_second = 0;
unsigned char current_month = 1;
unsigned char current_day = 1;
unsigned char last_minute = 0xFF;
unsigned char last_second = 0xFF;

// 倒计时变量
unsigned long countdown_seconds = 0;
bit countdown_running = 0;
unsigned char countdown_minutes = 0;
unsigned char countdown_secs = 0;

// 定时器变量
unsigned long timer_seconds = 0;
bit timer_running = 0;
unsigned char timer_minutes = 0;
unsigned char timer_secs = 0;

// 定时器滴答计数
unsigned int tick_count = 0;

// ========== 延时函数（12MHz晶振） ==========
void delay_ms(unsigned int ms) {
    unsigned int i, j;
    for(i = 0; i < ms; i++)
        for(j = 0; j < 120; j++);
}

void DS1302_Delay(void) {
    _nop_(); _nop_(); _nop_(); _nop_();
}

// ========== DS1302实时时钟驱动 ==========
void DS1302_WriteByte(unsigned char dat) {
    unsigned char i;
    for(i = 0; i < 8; i++) {
        DAT = dat & 0x01;
        DS1302_Delay();
        CLK = 1; DS1302_Delay();
        CLK = 0; DS1302_Delay();
        dat >>= 1;
    }
}

unsigned char DS1302_ReadByte(void) {
    unsigned char i, dat = 0;
    DAT = 1;  // 释放数据线，让DS1302输出
    DS1302_Delay();
    for(i = 0; i < 8; i++) {
        CLK = 1; DS1302_Delay();
        if(DAT) dat |= (0x01 << i);
        CLK = 0; DS1302_Delay();
    }
    return dat;
}

void DS1302_Write(unsigned char addr, unsigned char dat) {
    RST = 0; CLK = 0;
    DS1302_Delay();
    RST = 1;
    DS1302_Delay();
    DS1302_WriteByte(addr);
    DS1302_WriteByte(dat);
    DAT = 1;
    CLK = 0; RST = 0;
}

unsigned char DS1302_Read(unsigned char addr) {
    unsigned char dat;
    RST = 0; CLK = 0;
    DS1302_Delay();
    RST = 1;
    DS1302_Delay();
    DS1302_WriteByte(addr | 0x01);  // 读取命令：地址|0x01
    DAT = 1;
    DS1302_Delay();
    dat = DS1302_ReadByte();
    CLK = 0; RST = 0;
    return dat;
}

// BCD码转十进制
unsigned char BCD_to_DEC(unsigned char bcd) {
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

// 十进制转BCD码
unsigned char DEC_to_BCD(unsigned char dec) {
    return ((dec / 10) << 4) | (dec % 10);
}

bit Is_Leap_Year(unsigned char year) {
    unsigned int full_year = year + 2000;

    if((full_year % 400) == 0) return 1;
    if((full_year % 100) == 0) return 0;
    if((full_year % 4) == 0) return 1;
    return 0;
}

bit Is_Valid_DateTime(unsigned char year, unsigned char month, unsigned char day,
                      unsigned char hour, unsigned char minute, unsigned char second) {
    unsigned char max_day;

    if(month == 0 || month > 12) return 0;
    if(hour > 23 || minute > 59 || second > 59) return 0;

    switch(month) {
        case 1: case 3: case 5: case 7: case 8: case 10: case 12:
            max_day = 31;
            break;
        case 4: case 6: case 9: case 11:
            max_day = 30;
            break;
        case 2:
            max_day = Is_Leap_Year(year) ? 29 : 28;
            break;
        default:
            return 0;
    }

    if(day == 0 || day > max_day) return 0;
    return 1;
}

bit Parse_Number_Field(unsigned char *buffer, unsigned char *index,
                       unsigned char min_digits, unsigned char max_digits,
                       unsigned char end_char, unsigned int *value) {
    unsigned char digits = 0;
    unsigned int result = 0;

    while(buffer[*index] != '\0' && buffer[*index] != end_char) {
        if(buffer[*index] < '0' || buffer[*index] > '9' || digits >= max_digits) {
            return 0;
        }

        result = result * 10 + (buffer[*index] - '0');
        (*index)++;
        digits++;
    }

    if(digits < min_digits || digits > max_digits) {
        return 0;
    }

    if(end_char == '\0') {
        if(buffer[*index] != '\0') {
            return 0;
        }
    }
    else if(buffer[*index] != end_char) {
        return 0;
    }

    *value = result;
    if(end_char != '\0') {
        (*index)++;
    }
    return 1;
}


// 读取完整时间（时、分、秒）
void DS1302_GetFullTime() {
    unsigned char sec_first, sec_second, min, hour;

    do {
        sec_first = DS1302_Read(0x81);   // 秒寄存器
        min = DS1302_Read(0x83);         // 分寄存器
        hour = DS1302_Read(0x85);        // 时寄存器
        sec_second = DS1302_Read(0x81);  // 再读一次秒，避免跨秒造成时分秒不一致
    } while((sec_first & 0x7F) != (sec_second & 0x7F));

    current_second = BCD_to_DEC(sec_second & 0x7F);
    current_minute = BCD_to_DEC(min & 0x7F);
    current_hour = BCD_to_DEC(hour & 0x3F);
}

// 读取日期（月、日）
void DS1302_GetDate() {
    unsigned char day, month;
    
    day = DS1302_Read(0x87);   // 日寄存器
    delay_ms(1);
    
    month = DS1302_Read(0x89); // 月寄存器
    delay_ms(1);
    
    current_day = BCD_to_DEC(day);
    current_month = BCD_to_DEC(month);
}

// 设置完整时间日期
void DS1302_SetFullTime(unsigned char year, unsigned char month, unsigned char day,
                       unsigned char hour, unsigned char minute, unsigned char second) {
    DS1302_Write(0x8E, 0x00);  // 取消写保护
    delay_ms(2);
    
    DS1302_Write(0x80, DEC_to_BCD(second) & 0x7F);  // 秒，启动时钟（CH=0）
    delay_ms(2);
    DS1302_Write(0x82, DEC_to_BCD(minute));         // 分钟
    delay_ms(2);
    DS1302_Write(0x84, DEC_to_BCD(hour) & 0x3F);    // 小时，24小时制
    delay_ms(2);
    
    DS1302_Write(0x86, DEC_to_BCD(day));            // 日
    delay_ms(2);
    DS1302_Write(0x88, DEC_to_BCD(month));          // 月
    delay_ms(2);
    DS1302_Write(0x8C, DEC_to_BCD(year));           // 年
    delay_ms(2);
    
    DS1302_Write(0x8E, 0x80);  // 恢复写保护
    delay_ms(2);
}

// 检查DS1302是否工作正常
bit Check_DS1302(void) {
    unsigned char sec = DS1302_Read(0x81) & 0x7F;
    unsigned char min = DS1302_Read(0x83) & 0x7F;
    unsigned char hour = DS1302_Read(0x85) & 0x3F;
    unsigned char day = DS1302_Read(0x87) & 0x3F;
    unsigned char month = DS1302_Read(0x89) & 0x1F;

    if(BCD_to_DEC(sec) > 59) {
        return 0;
    }

    if(BCD_to_DEC(min) > 59 || BCD_to_DEC(hour) > 23) {
        return 0;
    }

    if(BCD_to_DEC(day) == 0 || BCD_to_DEC(day) > 31) {
        return 0;
    }

    if(BCD_to_DEC(month) == 0 || BCD_to_DEC(month) > 12) {
        return 0;
    }

    return 1;
}

// DS1302初始化 
void DS1302_Init(void) {
    unsigned char hour_reg;
    
    RST = 0;
    CLK = 0;
    DAT = 0;
    delay_ms(10);

    // 如果时钟停止、掉电后数据无效或首次使用，初始化时间
    if(!Check_DS1302()) {
        // 设置固定时间：2026年1月5日 21:40:00
        DS1302_SetFullTime(26, 1, 5, 21, 59, 45);
    }
    else {
        // 时钟已经在运行，确保是24小时制
        hour_reg = DS1302_Read(0x85);
        if(hour_reg & 0x40) {  // 检查是否为12小时制
            DS1302_Write(0x8E, 0x00);  // 取消写保护
            DS1302_Write(0x84, hour_reg & 0xBF);  // 设置为24小时制
            DS1302_Write(0x8E, 0x80);  // 恢复写保护
        }
    }
    
    delay_ms(10);
}

// ========== PCA9685驱动 - 模块1 ==========
void PCA1_Start(void) {
    SDA1 = 1; SCL1 = 1; _nop_(); _nop_();
    SDA1 = 0; _nop_(); _nop_(); SCL1 = 0;
}

void PCA1_Stop(void) {
    SDA1 = 0; SCL1 = 1; _nop_(); _nop_();
    SDA1 = 1; _nop_(); _nop_();
}

bit PCA1_WriteByte(unsigned char dat) {
    unsigned char i;
    bit ack;
    
    for(i = 0; i < 8; i++) {
        SDA1 = (dat & 0x80) ? 1 : 0;
        SCL1 = 1; _nop_(); _nop_();
        SCL1 = 0; _nop_(); _nop_();
        dat <<= 1;
    }
    
    SDA1 = 1; _nop_(); _nop_();
    SCL1 = 1; _nop_(); _nop_();
    ack = SDA1;
    SCL1 = 0; _nop_(); _nop_();
    
    return ack;
}

void PCA1_Write(unsigned char reg, unsigned char dat) {
    PCA1_Start();
    PCA1_WriteByte(0x80);
    PCA1_WriteByte(reg);
    PCA1_WriteByte(dat);
    PCA1_Stop();
    delay_ms(1);
}

void PCA1_SetPulse(unsigned char channel, unsigned int pulse) {
    PCA1_Write(0x06 + 4*channel, 0x00);
    PCA1_Write(0x07 + 4*channel, 0x00);
    PCA1_Write(0x08 + 4*channel, pulse & 0xFF);
    PCA1_Write(0x09 + 4*channel, pulse >> 8);
}

void PCA1_Init(void) {
    PCA1_Write(0x00, 0x10);
    delay_ms(10);
    PCA1_Write(0xFE, 121);
    delay_ms(10);
    PCA1_Write(0x00, 0xA0);
    delay_ms(10);
}

// ========== PCA9685驱动 - 模块2 ==========
void PCA2_Start(void) {
    SDA2 = 1; SCL2 = 1; _nop_(); _nop_();
    SDA2 = 0; _nop_(); _nop_(); SCL2 = 0;
}

void PCA2_Stop(void) {
    SDA2 = 0; SCL2 = 1; _nop_(); _nop_();
    SDA2 = 1; _nop_(); _nop_();
}

bit PCA2_WriteByte(unsigned char dat) {
    unsigned char i;
    bit ack;
    
    for(i = 0; i < 8; i++) {
        SDA2 = (dat & 0x80) ? 1 : 0;
        SCL2 = 1; _nop_(); _nop_();
        SCL2 = 0; _nop_(); _nop_();
        dat <<= 1;
    }
    
    SDA2 = 1; _nop_(); _nop_();
    SCL2 = 1; _nop_(); _nop_();
    ack = SDA2;
    SCL2 = 0; _nop_(); _nop_();
    
    return ack;
}

void PCA2_Write(unsigned char reg, unsigned char dat) {//reg 寄存器地址    
    PCA2_Start();
    PCA2_WriteByte(0x82);
    PCA2_WriteByte(reg);
    PCA2_WriteByte(dat);
    PCA2_Stop();
    delay_ms(1);
}

void PCA2_SetPulse(unsigned char channel, unsigned int pulse) {	//通道号  角度
    PCA2_Write(0x06 + 4*channel, 0x00);//12位寄存器  高
    PCA2_Write(0x07 + 4*channel, 0x00);//低
    PCA2_Write(0x08 + 4*channel, pulse & 0xFF);//12位寄存器  高
    PCA2_Write(0x09 + 4*channel, pulse >> 8);//低
}

void PCA2_Init(void) {
    PCA2_Write(0x00, 0x10);
    delay_ms(10);
    PCA2_Write(0xFE, 121);
    delay_ms(10);
    PCA2_Write(0x00, 0xA0);
    delay_ms(10);
}

// ========== 显示驱动 ==========
unsigned char code SEGMENT_CODE[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

unsigned int code INIT_PULSE[7] = {
    SERVO_OFF_1, SERVO_OFF_1, SERVO_OFF_1,
    SERVO_OFF_0, SERVO_OFF_0, SERVO_OFF_0, SERVO_OFF_0
};

void Display_Digit1(unsigned char position, unsigned char number) {
    unsigned char pattern = SEGMENT_CODE[number];
    unsigned char base_channel = (position == 0) ? 0 : 7;
    unsigned char i;
    
    for(i = 0; i < 7; i++) {
        if(pattern & (1 << i)) {
            PCA1_SetPulse(base_channel + i, SERVO_ON);
        } else {
            PCA1_SetPulse(base_channel + i, INIT_PULSE[i]);
        }
    }
}

void Display_Digit2(unsigned char position, unsigned char number) {
    unsigned char pattern = SEGMENT_CODE[number];
    unsigned char base_channel = (position == 0) ? 0 : 7;
    unsigned char i;
    
    for(i = 0; i < 7; i++) {
        if(pattern & (1 << i)) {
            PCA2_SetPulse(base_channel + i, SERVO_ON);
        } else {
            PCA2_SetPulse(base_channel + i, INIT_PULSE[i]);
        }
    }
}

void Display_HourMinute(unsigned char hour, unsigned char minute) {
    Display_Digit1(0, hour / 10);
    Display_Digit1(1, hour % 10);
    Display_Digit2(0, minute / 10);
    Display_Digit2(1, minute % 10);
}

void Display_Test88(void) {
    Display_Digit1(0, 8);
    Display_Digit1(1, 8);
    Display_Digit2(0, 8);
    Display_Digit2(1, 8);
}

void Display_MinuteSecond(unsigned char minute, unsigned char second) {
    Display_Digit1(0, minute / 10);
    Display_Digit1(1, minute % 10);
    Display_Digit2(0, second / 10);
    Display_Digit2(1, second % 10);
}

void Display_Date(unsigned char month, unsigned char day) {
    Display_Digit1(0, month / 10);
    Display_Digit1(1, month % 10);
    Display_Digit2(0, day / 10);
    Display_Digit2(1, day % 10);
}

void Display_Countdown(unsigned char minutes, unsigned char seconds) {//倒计时
    if(minutes > 99) minutes = 99;
    
    Display_Digit1(0, minutes / 10);
    Display_Digit1(1, minutes % 10);
    Display_Digit2(0, seconds / 10);
    Display_Digit2(1, seconds % 10);
}

void Display_Timer(unsigned char minutes, unsigned char seconds) {//计时
    Display_Digit1(0, minutes / 10);
    Display_Digit1(1, minutes % 10);
    Display_Digit2(0, seconds / 10);
    Display_Digit2(1, seconds % 10);
}

void Reset_All_Servos(void) {
    unsigned char i;
    
    for(i = 0; i < 14; i++) {
        PCA1_SetPulse(i, INIT_PULSE[i % 7]);
    }
    
    for(i = 0; i < 14; i++) {
        PCA2_SetPulse(i, INIT_PULSE[i % 7]);
    }
}

// ========== 倒计时和定时器处理 ==========
void Update_Countdown(void) { 
    if(countdown_running && countdown_seconds > 0) {
        countdown_seconds--;
        
        countdown_minutes = (unsigned char)(countdown_seconds / 60);
        countdown_secs = (unsigned char)(countdown_seconds % 60);
        
        if(countdown_seconds == 0) {
            countdown_running = 0;
        }
    }
}

void Update_Timer(void) {
    if(timer_running) {	// 计时器运行标志
        timer_seconds++;	// 计时器总秒数
        timer_minutes = (unsigned char)(timer_seconds / 60);
        timer_secs = (unsigned char)(timer_seconds % 60);
    }
}

// ========== 串口通信 ==========
void UART_Init(void) {
    SCON = 0x50;
    TMOD &= 0x0F;
    TMOD |= 0x20;
    TH1 = 0xF3;
    TL1 = 0xF3;
    TR1 = 1;
    ES = 1;
    EA = 1;
}

void UART_SendByte(unsigned char dat) {
    SBUF = dat;
    while(!TI);
    TI = 0;
}

void UART_SendString(unsigned char *str) {
    while(*str) {
        UART_SendByte(*str++);
    }
}

void UART_SendTwoDigits(unsigned char value) {
    UART_SendByte((value / 10) + '0');
    UART_SendByte((value % 10) + '0');
}

void UART_SendCurrentTime(void) {
    UART_SendString("RTC:");
    UART_SendString("20");
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x8D)));
    UART_SendByte('-');
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x89) & 0x1F));
    UART_SendByte('-');
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x87) & 0x3F));
    UART_SendByte(' ');
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x85) & 0x3F));
    UART_SendByte(':');
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x83) & 0x7F));
    UART_SendByte(':');
    UART_SendTwoDigits(BCD_to_DEC(DS1302_Read(0x81) & 0x7F));
    UART_SendString("\r\n");
}

void Handle_UART_Line_Command(void) {
    unsigned char index = 0;
    unsigned char year, month, day, hour, minute, second;
    unsigned int full_year;
    unsigned int field_value;

    uart_line_ready = 0;

    UART_SendString("RX:");
    UART_SendString(uart_rx_buffer);
    UART_SendString("\r\n");

    if(uart_rx_index == 2 && uart_rx_buffer[0] == 'T' && uart_rx_buffer[1] == 'S') {
        system_active = 1;
        uart_test_display_lock = 1;
        display_mode = 0;
        Display_Test88();
        last_minute = 0xFF;
        last_second = 0xFF;
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("OK\r\n");
        return;
    }

    if(uart_rx_index == 2 && uart_rx_buffer[0] == 'T' && uart_rx_buffer[1] == 'R') {
        DS1302_GetFullTime();
        DS1302_GetDate();
        system_active = 1;
        uart_test_display_lock = 0;
        display_mode = 0;
        Display_HourMinute(current_hour, current_minute);
        last_minute = current_minute;
        last_second = current_second;
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("OK\r\n");
        return;
    }

    if(uart_rx_index < 17 || uart_rx_index > 19) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR LEN\r\n");
        return;
    }

    if(!Parse_Number_Field(uart_rx_buffer, &index, 4, 4, '-', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR YEAR\r\n");
        return;
    }

    full_year = field_value;
    if(full_year < 2000 || full_year > 2099) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR YEARRANGE\r\n");
        return;
    }
    year = (unsigned char)(full_year - 2000);

    if(!Parse_Number_Field(uart_rx_buffer, &index, 1, 2, '-', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR MONTH\r\n");
        return;
    }
    month = (unsigned char)field_value;

    if(!Parse_Number_Field(uart_rx_buffer, &index, 1, 2, ' ', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR DAY\r\n");
        return;
    }
    day = (unsigned char)field_value;

    if(!Parse_Number_Field(uart_rx_buffer, &index, 1, 2, ':', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR HOUR\r\n");
        return;
    }
    hour = (unsigned char)field_value;

    if(!Parse_Number_Field(uart_rx_buffer, &index, 1, 2, ':', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR MIN\r\n");
        return;
    }
    minute = (unsigned char)field_value;

    if(!Parse_Number_Field(uart_rx_buffer, &index, 1, 2, '\0', &field_value)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR SEC\r\n");
        return;
    }
    second = (unsigned char)field_value;

    if(!Is_Valid_DateTime(year, month, day, hour, minute, second)) {
        uart_rx_index = 0;
        uart_rx_buffer[0] = '\0';
        UART_SendString("ERR RANGE\r\n");
        return;
    }

    DS1302_SetFullTime(year, month, day, hour, minute, second);
    DS1302_GetFullTime();
    DS1302_GetDate();
    system_active = 1;
    uart_test_display_lock = 0;
    display_mode = 0;
    Display_HourMinute(current_hour, current_minute);
    last_minute = current_minute;
    last_second = current_second;
    uart_rx_index = 0;
    uart_rx_buffer[0] = '\0';

    UART_SendCurrentTime();
    UART_SendString("OK\r\n");
}

void UART_ISR(void) interrupt 4 {
    if(RI) {
        unsigned char rx_dat;
        RI = 0;
        rx_dat = SBUF;

        if(rx_dat == '\r' || rx_dat == '\n') {
            if(uart_rx_index > 0) {
                uart_rx_buffer[uart_rx_index] = '\0';
                uart_line_ready = 1;
            }
        }
        else if((rx_dat >= '0' && rx_dat <= '9') ||
                (rx_dat >= 'A' && rx_dat <= 'Z') ||
                (rx_dat >= 'a' && rx_dat <= 'z') ||
                rx_dat == '-' || rx_dat == ':' || rx_dat == ' ') {
            if(uart_rx_index < sizeof(uart_rx_buffer) - 1) {
                uart_rx_buffer[uart_rx_index++] = rx_dat;
            }
            else {
                uart_rx_index = 0;
            }
        }
        else {
            voice_cmd = rx_dat;
            cmd_received = 1;
        }
    }
}

// ========== 语音指令处理 ==========
void Process_Voice_Command(unsigned char cmd) {
    
    switch(cmd) {
        case 0x01:  // "布鲁斯" - 激活
            system_active = 1;
            display_mode = 0;
            DS1302_GetFullTime();
            DS1302_GetDate();
            Display_HourMinute(current_hour, current_minute);
            break;
            
        case 0x02:  // "显示分钟"
            system_active = 1;
            display_mode = 1;
            DS1302_GetFullTime();
            Display_MinuteSecond(current_minute, current_second);
            break;
            
        case 0x03:  // "显示时间"
            system_active = 1;
            display_mode = 0;
            DS1302_GetFullTime();
            Display_HourMinute(current_hour, current_minute);
            break;
            
        case 0x04:  // "显示当前日期"
            system_active = 1;
            display_mode = 2;
            DS1302_GetDate();
            Display_Date(current_month, current_day);
            break;
            
        case 0x05:  // "倒计时一分钟"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_1MIN;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x06:  // "倒计时十分钟"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_10MIN;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x07:  // "倒计时一小时"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_1HOUR;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x08:  // "开始计时"
            system_active = 1;
            display_mode = 4;
            timer_running = 1;
            timer_seconds = 0;
            timer_minutes = 0;
            timer_secs = 0;
            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x09:  // "暂停计时"
            timer_running = 0;
            display_mode = 4;
            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x0A:  // "暂停倒计时"
//            countdown_running = 0;
//            display_mode = 3;
//            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x0B:  // "继续倒计时"
            if(countdown_seconds > 0) {
//                countdown_running = 1;
//                display_mode = 3;
//                Display_Countdown(countdown_minutes, countdown_secs);
            }
            break;
            
        case 0x0C:  // "继续计时"
//            timer_running = 1;
//            display_mode = 4;
//            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x13:  // "休息" - 休眠
            system_active = 0;
            display_mode = 0;
            timer_running = 0;
            countdown_running = 0;
            Reset_All_Servos();
            break;
            
        default:
            break;
    }
}

// ========== 定时器0初始化 ==========
void Timer0_Init(void) {
    TMOD |= 0x01;
    TH0 = 0x3C;
    TL0 = 0xB0;
    ET0 = 1;
    TR0 = 1;
}

// 定时器0中断服务函数
void Timer0_ISR(void) interrupt 1 {
    TH0 = 0x3C;
    TL0 = 0xB0;
    
    tick_count++;
    if(tick_count >= 20) {
        tick_count = 0;
        
        Update_Countdown();//倒计时
        Update_Timer();//计时
    }
}

// ========== 调试函数 ==========
//void Debug_PrintTime() {
//    // 读取当前时间
//    DS1302_GetFullTime();
//    DS1302_GetDate();
//    
//    // 将时间发送到串口
//    SBUF = 'H';
//    while(!TI); TI = 0;
//    SBUF = current_hour / 10 + '0';
//    while(!TI); TI = 0;
//    SBUF = current_hour % 10 + '0';
//    while(!TI); TI = 0;
//    
//    SBUF = ':';
//    while(!TI); TI = 0;
//    
//    SBUF = current_minute / 10 + '0';
//    while(!TI); TI = 0;
//    SBUF = current_minute % 10 + '0';
//    while(!TI); TI = 0;
//    
//    SBUF = ':';
//    while(!TI); TI = 0;
//    
//    SBUF = current_second / 10 + '0';
//    while(!TI); TI = 0;
//    SBUF = current_second % 10 + '0';
//    while(!TI); TI = 0;
//    
//    SBUF = '\r';
//    while(!TI); TI = 0;
//    SBUF = '\n';
//    while(!TI); TI = 0;
//}

// ========== 主函数 ==========
void main(void) {
    unsigned char i;
    static unsigned char time_refresh_counter = 0;
//    static unsigned char debug_counter = 0;
    
    // 用于检测显示值是否变化的静态变量
    static unsigned char last_display_minutes = 0xFF;
    static unsigned char last_display_seconds = 0xFF;
    static unsigned char last_day = 0xFF;
    
    // ========== 初始化 ==========
    // 按正确顺序初始化硬件
    UART_Init();
    PCA1_Init();
    PCA2_Init();
    DS1302_Init();
    Timer0_Init();
    
    delay_ms(1000);
    
    // 舵机复位
    Reset_All_Servos();
    delay_ms(2000);
    
    // 强制设置时间为21:40:00（无论DS1302是否正在运行）
    //DS1302_SetFullTime(26, 1, 5,22, 02, 55);
    
    // 读取并显示初始时间
    DS1302_GetFullTime();
    DS1302_GetDate();
    Display_HourMinute(current_hour, current_minute);
    last_minute = current_minute;
    last_second = current_second;
    
    // 主循环
    while(1) {
        if(uart_line_ready) {
            Handle_UART_Line_Command();
        }

        // 处理语音指令
        if(cmd_received) {
            cmd_received = 0;
            Process_Voice_Command(voice_cmd);
            voice_cmd = 0;
        }
        
        // 系统活动时更新显示
        if(system_active) {
            // 每秒读取一次DS1302时间
            if(++time_refresh_counter >= 10) {
                time_refresh_counter = 0;
                DS1302_GetFullTime();
                DS1302_GetDate();
            }
            
//            // 每5秒输出一次调试信息到串口
//            if(++debug_counter >= 50) {
//                debug_counter = 0;
//                Debug_PrintTime();
//            }
            
            switch(display_mode) {
                case 0: // 时间模式
                    if(uart_test_display_lock) {
                        Display_Test88();
                    }
                    else if(current_minute != last_minute) {
                        Display_HourMinute(current_hour, current_minute);
                        last_minute = current_minute;
                    }
                    break;
                    
                case 1: // 分钟模式
                    if(current_second != last_second || current_minute != last_minute) {
                        Display_MinuteSecond(current_minute, current_second);
                        last_second = current_second;
                        last_minute = current_minute;
                    }
                    break;
                    
                case 2: // 日期模式
                    if(current_day != last_day) {
                        Display_Date(current_month, current_day);
                        last_day = current_day;
                    }
                    break;
                    
                case 3: // 倒计时模式
                    if(countdown_minutes != last_display_minutes || 
                       countdown_secs != last_display_seconds) {
                        Display_Countdown(countdown_minutes, countdown_secs);
                        last_display_minutes = countdown_minutes;
                        last_display_seconds = countdown_secs;
                    }
                    break;
                    
                case 4: // 定时器模式
                    if(timer_minutes != last_display_minutes || 
                       timer_secs != last_display_seconds) {
                        Display_Timer(timer_minutes, timer_secs);
                        last_display_minutes = timer_minutes;
                        last_display_seconds = timer_secs;
                    }
                    break;
            }
        }
        
        // 短延时防止长时占用CPU
        for(i = 0; i < 10; i++) {
            if(cmd_received) break;
            delay_ms(10);
        }
    }
}