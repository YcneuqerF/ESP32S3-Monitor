#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "xl9555.h"
#include "spi.h"


/* 引脚定义 */

#define LCD_NUM_DC      GPIO_NUM_40     /* LCD_DC 拉低是发命令，拉高是发数据 */
#define LCD_NUM_CS      GPIO_NUM_21



/* IO操作 */
#define LCD_WR(x)       do{ x ? \
                            (gpio_set_level(LCD_NUM_DC, 1)):    \
                            (gpio_set_level(LCD_NUM_DC, 0));    \
                        }while(0)

#define LCD_CS(x)       do{ x ? \
                            (gpio_set_level(LCD_NUM_CS, 1)):    \
                            (gpio_set_level(LCD_NUM_CS, 0));    \
                        }while(0)

#define LCD_PWR(x)       do{ x ? \
                            (xl9555_pin_write(SLCD_PWR_IO, 1)): \
                            (xl9555_pin_write(SLCD_PWR_IO, 0)); \
                        }while(0)

#define LCD_RST(x)       do{ x ? \
                            (xl9555_pin_write(SLCD_RST_IO, 1)): \
                            (xl9555_pin_write(SLCD_RST_IO, 0)); \
                        }while(0)

/* 常用颜色值 */
#define WHITE           0xFFFF      /* 白色 */
#define BLACK           0x0000      /* 黑色 */
#define RED             0xF800      /* 红色 */
#define GREEN           0x07E0      /* 绿色 */
#define BLUE            0x001F      /* 蓝色 */ 
#define MAGENTA         0XF81F      /* 品红色/紫红色 = BLUE + RED */
#define YELLOW          0XFFE0      /* 黄色 = GREEN + RED */
#define CYAN            0X07FF      /* 青色 = GREEN + BLUE */  

/* 非常用颜色 */
#define BROWN           0XBC40      /* 棕色 */
#define BRRED           0XFC07      /* 棕红色 */
#define GRAY            0X8430      /* 灰色 */ 
#define DARKBLUE        0X01CF      /* 深蓝色 */
#define LIGHTBLUE       0X7D7C      /* 浅蓝色 */ 
#define GRAYBLUE        0X5458      /* 灰蓝色 */ 
#define LIGHTGREEN      0X841F      /* 浅绿色 */  
#define LGRAY           0XC618      /* 浅灰色(PANNEL),窗体背景色 */ 
#define LGRAYBLUE       0XA651      /* 浅灰蓝色(中间层颜色) */ 
#define LBBLUE          0X2B12      /* 浅棕蓝色(选择条目的反色) */ 

/* 扫描方向定义 */
#define L2R_U2D         0           /* 从左到右,从上到下 */
#define L2R_D2U         1           /* 从左到右,从下到上 */
#define R2L_U2D         2           /* 从右到左,从上到下 */
#define R2L_D2U         3           /* 从右到左,从下到上 */
#define U2D_L2R         4           /* 从上到下,从左到右 */
#define U2D_R2L         5           /* 从上到下,从右到左 */
#define D2U_L2R         6           /* 从下到上,从左到右 */
#define D2U_R2L         7           /* 从下到上,从右到左 */

#define DFT_SCAN_DIR    L2R_U2D     /* 默认的扫描方向 */

/* 屏幕选择 */
#define LCD_320X240     0
#define LCD_240X240     1

#define LCD_SHOW_TITLE_ON_2P4(title,color)\
    lcd_show_string(\
        (320-strlen(title)*(24/2))/2,\
        8,\
        strlen((title))*(24/2),\
        24,\
        24,\
        title,\
        color\
)


/* LCD信息结构体 */
/**
 * @brief LCD 尺寸、扫描方向及控制命令的运行时配置。
 */
typedef struct _lcd_obj_t
{
    uint16_t        width;          /**< 屏幕宽度，单位像素 */
    uint16_t        height;         /**< 屏幕高度，单位像素 */
    uint8_t         dir;            /**< 显示方向：0 为竖屏，1 为横屏 */
    uint16_t        wramcmd;        /**< 写入显存的命令 */
    uint16_t        setxcmd;        /**< 设置横坐标的命令 */
    uint16_t        setycmd;        /**< 设置纵坐标的命令 */
    uint16_t        wr;             /**< 命令或数据 IO */
    uint16_t        cs;             /**< 片选 IO */
} lcd_obj_t;

/* LCD需要初始化一组命令/参数值。它们存储在此结构中  */
/**
 * @brief LCD 初始化命令及其附带数据。
 */
typedef struct
{
    uint8_t cmd;       /**< 初始化命令 */
    uint8_t data[16];  /**< 命令附带的数据 */
    uint8_t databytes; /**< 数据字节数及延时/结束标志 */
} lcd_init_cmd_t;

/* LCD缓存大小设置，修改此值时请注意！！！！修改这两个值时可能会影响以下函数 lcd_clear/lcd_fill/lcd_draw_line */
#define LCD_TOTAL_BUF_SIZE      (320 * 240 * 2)
#define LCD_BUF_SIZE            15360

/* 导出相关变量 */

extern lcd_obj_t lcd_self;
// extern uint8_t lcd_buf[LCD_TOTAL_BUF_SIZE];

/* 整个屏幕要加载的字节数，如果是2.4寸，那就是320 * 240 * 2 = 153600 */
#define SCREEN_TOTAL_BYTES lcd_self.width * lcd_self.height * 2U

/* 函数声明 */

/**
 * @brief 初始化 LCD 控制器并设置显示参数。
 * @retval 无。
 */
void lcd_init(void); 
/**
 * @brief       以一种颜色清空LCD屏
 * @param       color 清屏颜色
 * @retval      无
 */                                                                                                   
void lcd_clear(uint16_t color); 
// void lcd_scan_dir(uint8_t dir); /* lcd.c 内部使用 */

// void lcd_write_cmd(const uint8_t cmd); /* lcd.c 内部使用 */

/**
 * @brief Lcd write data.
 * @param data source bytes to write to LCD.
 * @param len buffer length in bytes.
 * @retval no return value.
 * @note 非NULL模式下，数据会先写入缓冲区而不是直接写lcd
 */
void lcd_write_data(const uint8_t *data, int len);                                                                     
// void lcd_write_data16(uint16_t data); /* lcd.c 内部使用 */
// void lcd_set_cursor(uint16_t xpos, uint16_t ypos); /* lcd.c 内部使用 */
/**
 * @brief       设置窗口大小，告诉lcd在哪个窗口画图
 * @param       xstar：左上角x轴
 * @param       ystar：左上角y轴
 * @param       xend：右下角x轴
 * @param       yend：右下角y轴
 * @retval      无
 */
void lcd_set_window(uint16_t xstar, uint16_t ystar,uint16_t xend,uint16_t yend);                                        
/**
 * @brief       在指定区域内填充单个颜色
 * @param       (sx,sy),(ex,ey):填充矩形对角坐标,区域大小为:(ex - sx + 1) * (ey - sy + 1)
 * @param       color:要填充的颜色(32位颜色,方便兼容LTDC)
 * @retval      无
 */
void lcd_fill(uint16_t sx, uint16_t sy, uint16_t ex, uint16_t ey, uint16_t color);                                      

// void lcd_display_dir(uint8_t dir); /* lcd.c 内部使用 */
// void lcd_hard_reset(void); /* lcd.c 内部使用 */
/**
 * @brief       开启或关闭内存帧缓冲绘制模式
 * @param       buffer [in] 大小为 lcd_self.width * lcd_self.height * 2 字节的 RGB565 缓冲区；
 *                         传 NULL 恢复直接写 LCD
 * @retval      无
 * @note        开启后 lcd_set_window/lcd_write_data 等绘制接口只写入该缓冲区，不产生 SPI 传输
 */
void lcd_framebuffer_set(uint8_t *buffer);
/**
 * @brief       将整屏 RGB565 帧缓冲分块发送到 LCD
 * @param       buffer [in] 帧缓冲首地址
 * @retval      无
 */
void lcd_framebuffer_flush(const uint8_t *buffer);

/**
 * @brief       显示len个数字
 * @param       x,y : 起始坐标
 * @param       num : 数值(0 ~ 2^32)
 * @param       len : 显示数字的位数
 * @param       size: 选择字体 12/16/24/32
 * @retval      无
 */
void lcd_show_num(uint16_t x, uint16_t y, uint32_t num, uint8_t len, uint8_t size, uint16_t color);                    
/**
 * @brief       扩展显示len个数字(高位是0也显示)
 * @param       x,y : 起始坐标
 * @param       num : 数值(0 ~ 2^32)
 * @param       len : 显示数字的位数
 * @param       size: 选择字体 12/16/24/32
 * @param       mode: 显示模式
 *              [7]:0,不填充;1,填充0.
 *              [6:1]:保留
 *              [0]:0,非叠加显示;1,叠加显示.
 * @param       color : 数字的颜色;
 * @retval      无
 */
void lcd_show_xnum(uint16_t x, uint16_t y, uint32_t num, uint8_t len, uint8_t size, uint8_t mode, uint16_t color);     
/**
 * @brief       显示字符串
 * @param       x,y         : 起始坐标
 * @param       width,height: 区域大小
 * @param       size        : 选择字体 12/16/24/32
 * @param       p           : 字符串首地址
 * @retval      无
 */
void lcd_show_string(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint8_t size, char *p, uint16_t color);   
/**
 * @brief       画一个矩形
 * @param       x1,y1   起点坐标
 * @param       x2,y2   终点坐标
 * @param       color 填充颜色
 * @retval      无
 */
void lcd_draw_rectangle(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,uint16_t color);                            

/**
 * @brief       沿当前 LCD 屏幕内边缘绘制圆角矩形边框
 * @param       color [in] 边框颜色（RGB565，例如 BLACK）
 * @param       thickness [in] 线宽，单位为像素；0 表示不绘制
 * @param       radius [in] 圆角半径，单位为像素；0 表示不绘制
 * @retval      无
 * @note        线宽和半径会限制在屏幕尺寸内，边框不覆盖屏幕外的像素。
 */
void lcd_draw_rounded_border(uint16_t color, uint8_t thickness, uint8_t radius);
/**
 * @brief       画水平线
 * @param       x0,y0: 起点坐标
 * @param       len  : 线长度
 * @param       color: 矩形的颜色
 * @retval      无
 */
void lcd_draw_hline(uint16_t x, uint16_t y, uint16_t len, uint16_t color);                                             

/**
 * @brief       画一个圆
 * @param       x0,y0   圆心坐标
 * @param       r   圆半径
 * @param       color 填充颜色
 * @retval      无
 */
void lcd_draw_circle(uint16_t x0, uint16_t y0, uint16_t r, uint16_t color);
// void lcd_draw_line(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color); /* lcd.c 内部使用 */
/**
 * @brief       绘画一个像素点
 * @param       self_in：LCD结构体
 * @param       x：x轴坐标
 * @param       y：y轴坐标
 * @param       color：颜色值
 * @retval      无
 */
void lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color);                                                           
/**
 * @brief       在指定位置显示一个字符
 * @param       x,y  : 坐标
 * @param       chr  : 要显示的字符:" "--->"~"
 * @param       size : 字体大小 12/16/24/32
 * @param       mode : 叠加方式(1); 非叠加方式(0);
 * @param       color : 字符的颜色;
 * @retval      无
 */
void lcd_show_char(uint16_t x, uint16_t y, uint8_t chr, uint8_t size, uint8_t mode, uint16_t color);                   

// uint32_t lcd_pow(uint8_t m, uint8_t n); /* lcd.c 内部使用 */

/**
 * @brief       打开LCD
 * @retval      mp_const_none：初始化成功
 */
void lcd_on(void);
/**
 * @brief       关闭LCD
 * @retval      mp_const_none：初始化成功
 */
void lcd_off(void);
