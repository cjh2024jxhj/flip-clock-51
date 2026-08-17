#include <REGX52.H>
#include <intrins.h>

// ========== 寮曡剼瀹氫箟 ==========
sbit SCL1 = P3^5;   // PCA9685妯″潡1鏃堕挓绾?
sbit SDA1 = P3^4;   // PCA9685妯″潡1鏁版嵁绾?
sbit SCL2 = P3^7;   // PCA9685妯″潡2鏃堕挓绾?
sbit SDA2 = P3^6;   // PCA9685妯″潡2鏁版嵁绾?

sbit CLK = P1^0;    // DS1302鏃堕挓绾?
sbit DAT = P1^1;    // DS1302鏁版嵁绾?
sbit RST = P1^2;    // DS1302澶嶄綅绾?

// ========== 甯搁噺瀹氫箟 ==========
#define SERVO_OFF_0  102    // 鑸垫満鍏抽棴浣嶇疆0锛堝搴?搴︼級
#define SERVO_ON     307    // 鑸垫満寮€鍚綅缃紙瀵瑰簲90搴︼紝鏄剧ず浣嶇疆锛?
#define SERVO_OFF_1  512    // 鑸垫満鍏抽棴浣嶇疆1锛堝搴?80搴︼級

// 鍊掕鏃堕璁炬椂闂达紙绉掞級
#define COUNTDOWN_1MIN     60     // 1鍒嗛挓
#define COUNTDOWN_10MIN    600    // 10鍒嗛挓
#define COUNTDOWN_1HOUR    3600   // 1灏忔椂

// ========== 鍏ㄥ眬鍙橀噺 ==========
unsigned char voice_cmd = 0;     // 璇煶鎸囦护
bit cmd_received = 0;           // 鎸囦护鎺ユ敹鏍囧織

// 绯荤粺鐘舵€?
bit system_active = 1;          // 绯荤粺娲诲姩鐘舵€?
unsigned char display_mode = 0; // 0=鏃堕棿,1=鍒嗛挓,2=鏃ユ湡,3=鍊掕鏃?4=瀹氭椂鍣?

// 鏃堕棿鍙橀噺
unsigned char current_hour = 0;
unsigned char current_minute = 0;
unsigned char current_second = 0;
unsigned char current_month = 1;
unsigned char current_day = 1;
unsigned char last_minute = 0xFF;
unsigned char last_second = 0xFF;

// 鍊掕鏃跺彉閲?
unsigned long countdown_seconds = 0;
bit countdown_running = 0;
unsigned char countdown_minutes = 0;
unsigned char countdown_secs = 0;

// 瀹氭椂鍣ㄥ彉閲?
unsigned long timer_seconds = 0;
bit timer_running = 0;
unsigned char timer_minutes = 0;
unsigned char timer_secs = 0;

// 瀹氭椂鍣ㄦ淮绛旇鏁?
unsigned int tick_count = 0;

// ========== 寤舵椂鍑芥暟锛?2MHz鏅舵尟锛?==========
void delay_ms(unsigned int ms) {
    unsigned int i, j;
    for(i = 0; i < ms; i++)
        for(j = 0; j < 120; j++);
}

// ========== DS1302瀹炴椂鏃堕挓椹卞姩 ==========
void DS1302_WriteByte(unsigned char dat) {
    unsigned char i;
    for(i = 0; i < 8; i++) {
        DAT = dat & 0x01;
        CLK = 1; _nop_(); _nop_();
        CLK = 0; _nop_(); _nop_();
        dat >>= 1;
    }
}

unsigned char DS1302_ReadByte(void) {
    unsigned char i, dat = 0;
    DAT = 1;  // 璁剧疆涓鸿緭鍏ユā寮?
    for(i = 0; i < 8; i++) {
        dat >>= 1;
        if(DAT) dat |= 0x80;
        CLK = 1; _nop_(); _nop_();
        CLK = 0; _nop_(); _nop_();
    }
    return dat;
}

void DS1302_Write(unsigned char addr, unsigned char dat) {
    RST = 0; CLK = 0;
    RST = 1;
    DS1302_WriteByte(addr);
    DS1302_WriteByte(dat);
    CLK = 0; RST = 0;
}

unsigned char DS1302_Read(unsigned char addr) {
    unsigned char dat;
    RST = 0; CLK = 0;
    RST = 1;
    DS1302_WriteByte(addr | 0x01);  // 璇诲彇鍛戒护锛氬湴鍧€|0x01
    dat = DS1302_ReadByte();
    CLK = 0; RST = 0;
    return dat;
}

// BCD鐮佽浆鍗佽繘鍒?
unsigned char BCD_to_DEC(unsigned char bcd) {
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

// 鍗佽繘鍒惰浆BCD鐮?
unsigned char DEC_to_BCD(unsigned char dec) {
    return ((dec / 10) << 4) | (dec % 10);
}

// 璇诲彇瀹屾暣鏃堕棿锛堟椂銆佸垎銆佺锛?
void DS1302_GetFullTime() {
    unsigned char sec, min, hour;
    
    sec = DS1302_Read(0x81);   // 绉掑瘎瀛樺櫒
    delay_ms(1);
    
    min = DS1302_Read(0x83);   // 鍒嗗瘎瀛樺櫒
    delay_ms(1);
    
    hour = DS1302_Read(0x85);  // 鏃跺瘎瀛樺櫒
    delay_ms(1);
    
    current_second = BCD_to_DEC(sec & 0x7F);
    current_minute = BCD_to_DEC(min);
    current_hour = BCD_to_DEC(hour & 0x3F);
}

// 璇诲彇鏃ユ湡锛堟湀銆佹棩锛?
void DS1302_GetDate() {
    unsigned char day, month;
    
    day = DS1302_Read(0x87);   // 鏃ュ瘎瀛樺櫒
    delay_ms(1);
    
    month = DS1302_Read(0x89); // 鏈堝瘎瀛樺櫒
    delay_ms(1);
    
    current_day = BCD_to_DEC(day);
    current_month = BCD_to_DEC(month);
}

// 璁剧疆瀹屾暣鏃堕棿鏃ユ湡
void DS1302_SetFullTime(unsigned char year, unsigned char month, unsigned char day,
                       unsigned char hour, unsigned char minute, unsigned char second) {
    DS1302_Write(0x8E, 0x00);  // 鍙栨秷鍐欎繚鎶?
    delay_ms(2);
    
    DS1302_Write(0x80, DEC_to_BCD(second) & 0x7F);  // 绉掞紝鍚姩鏃堕挓锛圕H=0锛?
    delay_ms(2);
    DS1302_Write(0x82, DEC_to_BCD(minute));         // 鍒嗛挓
    delay_ms(2);
    DS1302_Write(0x84, DEC_to_BCD(hour) & 0x3F);    // 灏忔椂锛?4灏忔椂鍒?
    delay_ms(2);
    
    DS1302_Write(0x86, DEC_to_BCD(day));            // 鏃?
    delay_ms(2);
    DS1302_Write(0x88, DEC_to_BCD(month));          // 鏈?
    delay_ms(2);
    DS1302_Write(0x8C, DEC_to_BCD(year));           // 骞?
    delay_ms(2);
    
    DS1302_Write(0x8E, 0x80);  // 鎭㈠鍐欎繚鎶?
    delay_ms(2);
}

// 妫€鏌S1302鏄惁宸ヤ綔姝ｅ父
bit Check_DS1302(void) {
    unsigned char sec = DS1302_Read(0x81);
    if(sec & 0x80) {
        return 0;
    }
    return 1;
}

// DS1302鍒濆鍖?
void DS1302_Init(void) {
    unsigned char test;
    
    RST = 0;
    CLK = 0;
    DAT = 0;
    delay_ms(10);
    
    // 妫€鏌ユ椂閽熸槸鍚﹀仠姝?
    test = DS1302_Read(0x81);
    
    // 濡傛灉鏃堕挓鍋滄鎴栭娆′娇鐢紝鍒濆鍖栨椂闂?
    if(test & 0x80) {
        // 璁剧疆鍥哄畾鏃堕棿锛?026骞?鏈?鏃?21:40:00
        DS1302_SetFullTime(26, 1, 5, 21, 59, 45);
    }
    else {
        // 鏃堕挓宸茬粡鍦ㄨ繍琛岋紝纭繚鏄?4灏忔椂鍒?
        unsigned char hour_reg = DS1302_Read(0x85);
        if(hour_reg & 0x40) {  // 妫€鏌ユ槸鍚︿负12灏忔椂鍒?
            DS1302_Write(0x8E, 0x00);  // 鍙栨秷鍐欎繚鎶?
            DS1302_Write(0x84, hour_reg & 0xBF);  // 璁剧疆涓?4灏忔椂鍒?
            DS1302_Write(0x8E, 0x80);  // 鎭㈠鍐欎繚鎶?
        }
    }
    
    delay_ms(10);
}

// ========== PCA9685椹卞姩 - 妯″潡1 ==========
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

// ========== PCA9685椹卞姩 - 妯″潡2 ==========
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

void PCA2_Write(unsigned char reg, unsigned char dat) {//reg 瀵勫瓨鍣ㄥ湴鍧€    
    PCA2_Start();
    PCA2_WriteByte(0x82);
    PCA2_WriteByte(reg);
    PCA2_WriteByte(dat);
    PCA2_Stop();
    delay_ms(1);
}

void PCA2_SetPulse(unsigned char channel, unsigned int pulse) {	//閫氶亾鍙? 瑙掑害
    PCA2_Write(0x06 + 4*channel, 0x00);//12浣嶅瘎瀛樺櫒  楂?
    PCA2_Write(0x07 + 4*channel, 0x00);//浣?
    PCA2_Write(0x08 + 4*channel, pulse & 0xFF);//12浣嶅瘎瀛樺櫒  楂?
    PCA2_Write(0x09 + 4*channel, pulse >> 8);//浣?
}

void PCA2_Init(void) {
    PCA2_Write(0x00, 0x10);
    delay_ms(10);
    PCA2_Write(0xFE, 121);
    delay_ms(10);
    PCA2_Write(0x00, 0xA0);
    delay_ms(10);
}

// ========== 鏄剧ず椹卞姩 ==========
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

void Display_Countdown(unsigned char minutes, unsigned char seconds) {//鍊掕鏃?
    if(minutes > 99) minutes = 99;
    
    Display_Digit1(0, minutes / 10);
    Display_Digit1(1, minutes % 10);
    Display_Digit2(0, seconds / 10);
    Display_Digit2(1, seconds % 10);
}

void Display_Timer(unsigned char minutes, unsigned char seconds) {//璁℃椂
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

// ========== 鍊掕鏃跺拰瀹氭椂鍣ㄥ鐞?==========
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
    if(timer_running) {	// 璁℃椂鍣ㄨ繍琛屾爣蹇?
        timer_seconds++;	// 璁℃椂鍣ㄦ€荤鏁?
        timer_minutes = (unsigned char)(timer_seconds / 60);
        timer_secs = (unsigned char)(timer_seconds % 60);
    }
}

// ========== 涓插彛閫氫俊 ==========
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

void UART_ISR(void) interrupt 4 {
    if(RI) {
        RI = 0;
        voice_cmd = SBUF;
        cmd_received = 1;
    }
}

// ========== 璇煶鎸囦护澶勭悊 ==========
void Process_Voice_Command(unsigned char cmd) {
    
    switch(cmd) {
        case 0x01:  // "甯冮瞾鏂? - 婵€娲?
            system_active = 1;
            display_mode = 0;
            DS1302_GetFullTime();
            DS1302_GetDate();
            Display_HourMinute(current_hour, current_minute);
            break;
            
        case 0x02:  // "鏄剧ず鍒嗛挓"
            system_active = 1;
            display_mode = 1;
            DS1302_GetFullTime();
            Display_MinuteSecond(current_minute, current_second);
            break;
            
        case 0x03:  // "鏄剧ず鏃堕棿"
            system_active = 1;
            display_mode = 0;
            DS1302_GetFullTime();
            Display_HourMinute(current_hour, current_minute);
            break;
            
        case 0x04:  // "鏄剧ず褰撳墠鏃ユ湡"
            system_active = 1;
            display_mode = 2;
            DS1302_GetDate();
            Display_Date(current_month, current_day);
            break;
            
        case 0x05:  // "鍊掕鏃朵竴鍒嗛挓"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_1MIN;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x06:  // "鍊掕鏃跺崄鍒嗛挓"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_10MIN;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x07:  // "鍊掕鏃朵竴灏忔椂"
            system_active = 1;
            display_mode = 3;
            countdown_seconds = COUNTDOWN_1HOUR;
            countdown_running = 1;
            countdown_minutes = (unsigned char)(countdown_seconds / 60);
            countdown_secs = (unsigned char)(countdown_seconds % 60);
            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x08:  // "寮€濮嬭鏃?
            system_active = 1;
            display_mode = 4;
            timer_running = 1;
            timer_seconds = 0;
            timer_minutes = 0;
            timer_secs = 0;
            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x09:  // "鏆傚仠璁℃椂"
            timer_running = 0;
            display_mode = 4;
            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x0A:  // "鏆傚仠鍊掕鏃?
//            countdown_running = 0;
//            display_mode = 3;
//            Display_Countdown(countdown_minutes, countdown_secs);
            break;
            
        case 0x0B:  // "缁х画鍊掕鏃?
            if(countdown_seconds > 0) {
//                countdown_running = 1;
//                display_mode = 3;
//                Display_Countdown(countdown_minutes, countdown_secs);
            }
            break;
            
        case 0x0C:  // "缁х画璁℃椂"
//            timer_running = 1;
//            display_mode = 4;
//            Display_Timer(timer_minutes, timer_secs);
            break;
            
        case 0x13:  // "浼戞伅" - 浼戠湢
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

// ========== 瀹氭椂鍣?鍒濆鍖?==========
void Timer0_Init(void) {
    TMOD |= 0x01;
    TH0 = 0x3C;
    TL0 = 0xB0;
    ET0 = 1;
    TR0 = 1;
}

// 瀹氭椂鍣?涓柇鏈嶅姟鍑芥暟
void Timer0_ISR(void) interrupt 1 {
    TH0 = 0x3C;
    TL0 = 0xB0;
    
    tick_count++;
    if(tick_count >= 20) {
        tick_count = 0;
        
        Update_Countdown();//鍊掕鏃?
        Update_Timer();//璁℃椂
    }
}

// ========== 璋冭瘯鍑芥暟 ==========
//void Debug_PrintTime() {
//    // 璇诲彇褰撳墠鏃堕棿
//    DS1302_GetFullTime();
//    DS1302_GetDate();
//    
//    // 灏嗘椂闂村彂閫佸埌涓插彛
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

// ========== 涓诲嚱鏁?==========
void main(void) {
    unsigned char i;
    static unsigned char time_refresh_counter = 0;
//    static unsigned char debug_counter = 0;
    
    // 鐢ㄤ簬妫€娴嬫樉绀哄€兼槸鍚﹀彉鍖栫殑闈欐€佸彉閲?
    static unsigned char last_display_minutes = 0xFF;
    static unsigned char last_display_seconds = 0xFF;
    static unsigned char last_day = 0xFF;
    
    // ========== 鍒濆鍖?==========
    // 鎸夋纭『搴忓垵濮嬪寲纭欢
    UART_Init();
    PCA1_Init();
    PCA2_Init();
    DS1302_Init();
    Timer0_Init();
    
    delay_ms(1000);
    
    // 鑸垫満澶嶄綅
    Reset_All_Servos();
    delay_ms(2000);
    
    // 寮哄埗璁剧疆鏃堕棿涓?1:40:00锛堟棤璁篋S1302鏄惁姝ｅ湪杩愯锛?
    //DS1302_SetFullTime(26, 1, 5,22, 02, 55);
    
    // 璇诲彇骞舵樉绀哄垵濮嬫椂闂?
    DS1302_GetFullTime();
    DS1302_GetDate();
    Display_HourMinute(current_hour, current_minute);
    last_minute = current_minute;
    last_second = current_second;
    
    // 涓诲惊鐜?
    while(1) {
        // 澶勭悊璇煶鎸囦护
        if(cmd_received) {
            cmd_received = 0;
            Process_Voice_Command(voice_cmd);
            voice_cmd = 0;
        }
        
        // 绯荤粺娲诲姩鏃舵洿鏂版樉绀?
        if(system_active) {
            // 姣忕璇诲彇涓€娆S1302鏃堕棿
            if(++time_refresh_counter >= 10) {
                time_refresh_counter = 0;
                DS1302_GetFullTime();
            }
            
//            // 姣?绉掕緭鍑轰竴娆¤皟璇曚俊鎭埌涓插彛
//            if(++debug_counter >= 50) {
//                debug_counter = 0;
//                Debug_PrintTime();
//            }
            
            switch(display_mode) {
                case 0: // 鏃堕棿妯″紡
                    if(current_minute != last_minute) {
                        Display_HourMinute(current_hour, current_minute);
                        last_minute = current_minute;
                    }
                    break;
                    
                case 1: // 鍒嗛挓妯″紡
                    if(current_second != last_second || current_minute != last_minute) {
                        Display_MinuteSecond(current_minute, current_second);
                        last_second = current_second;
                        last_minute = current_minute;
                    }
                    break;
                    
                case 2: // 鏃ユ湡妯″紡
                    if(current_day != last_day) {
                        Display_Date(current_month, current_day);
                        last_day = current_day;
                    }
                    break;
                    
                case 3: // 鍊掕鏃舵ā寮?
                    if(countdown_minutes != last_display_minutes || 
                       countdown_secs != last_display_seconds) {
                        Display_Countdown(countdown_minutes, countdown_secs);
                        last_display_minutes = countdown_minutes;
                        last_display_seconds = countdown_secs;
                    }
                    break;
                    
                case 4: // 瀹氭椂鍣ㄦā寮?
                    if(timer_minutes != last_display_minutes || 
                       timer_secs != last_display_seconds) {
                        Display_Timer(timer_minutes, timer_secs);
                        last_display_minutes = timer_minutes;
                        last_display_seconds = timer_secs;
                    }
                    break;
            }
        }
        
        // 鐭欢鏃堕槻姝㈤暱鏃跺崰鐢–PU
        for(i = 0; i < 10; i++) {
            if(cmd_received) break;
            delay_ms(10);
        }
    }
}