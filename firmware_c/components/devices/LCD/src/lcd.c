#define __LCD_VERSION__  "1.0"

#include "lcd.h"
#include "lcdfont.h"

#define SPI_LCD_TYPE    1           /* SPI接口屏幕类型（1：2.4寸SPILCD  0：1.3寸SPILCD） */  

spi_device_handle_t lcd_handle;
/**
 * lcd_buf是内部RAM中的静态数组，满足DMA可访问性，所以lcd_write_data可以走DMA
 */
static uint8_t lcd_buf[LCD_BUF_SIZE];
lcd_obj_t lcd_self;

/* 非NULL时绘制写入该RGB565内存缓冲区，而不是通过SPI直接写LCD */
static uint8_t *lcd_fb;
static uint16_t lcd_fb_x0, lcd_fb_y0, lcd_fb_x1, lcd_fb_y1;
static uint16_t lcd_fb_x, lcd_fb_y; 

/**
 * @brief 以轮询方式向 LCD 发送命令字节。
 * @param cmd [in] 传输的 8 位命令。
 * @retval 无。
 */
static void lcd_write_cmd(const uint8_t cmd)
{
    if (lcd_fb != NULL) return;
    LCD_WR(0);
    spi2_write_cmd(lcd_handle, cmd);
}

/**
 * @brief 把按 LCD 字节序排列的 RGB565 数据写入内存帧缓冲的当前窗口。
 * @param data [in] RGB565 数据，高字节在前。
 * @param len [in] 字节数。
 * @retval 无。
 */
static void lcd_fb_write_pixels(const uint8_t *data, int len)
{
    int i;
    for (i = 0; i + 1 < len; i += 2){
        size_t offset = ((size_t)lcd_fb_y * lcd_self.width + lcd_fb_x) * 2U;
        lcd_fb[offset] = data[i];
        lcd_fb[offset + 1] = data[i + 1];

        if (++lcd_fb_x > lcd_fb_x1){
            lcd_fb_x = lcd_fb_x0;
            if(++lcd_fb_y > lcd_fb_y1){
                lcd_fb_y = lcd_fb_y0;
            }
        }
    }
}

/**
 * @brief Lcd write data.
 * @param data source bytes to write to LCD.
 * @param len buffer length in bytes.
 * @retval no return value.
 * @note 非NULL模式下，数据会先写入缓冲区而不是直接写lcd
 */
void lcd_write_data(const uint8_t *data, int len)
{
    if(lcd_fb != NULL){
        lcd_fb_write_pixels(data, len);
        return;
    }
    LCD_WR(1);
    spi2_write_data(lcd_handle, data, len);
}

/**
 * @brief 以轮询方式向 LCD 发送一个 16 位 RGB565 数据。
 * @param data [in] 传输的 16 位数据。
 * @retval 无。
 */
static void lcd_write_data16(uint16_t data)
{
    uint8_t dataBuf[2] = {0,0};
    dataBuf[0] = data >> 8;
    dataBuf[1] = data & 0xFF;
    if(lcd_fb != NULL){
        lcd_fb_write_pixels(dataBuf, 2);
        return;
    }
    LCD_WR(1);
    spi2_write_data(lcd_handle, dataBuf,2);
}

/**
 * @brief Lcd set window.
 * @param xstar starting horizontal coordinate.
 * @param ystar starting vertical coordinate.
 * @param xend ending horizontal coordinate.
 * @param yend ending vertical coordinate.
 * @retval no return value.
 * @note 非NULL模式下，数据会先写入缓冲区而不是直接写lcd
 */
void lcd_set_window(uint16_t xstar, uint16_t ystar,uint16_t xend,uint16_t yend)
{	
    if (lcd_fb != NULL){
        if (xstar >= lcd_self.width) xstar = lcd_self.width - 1;
        if (xend >= lcd_self.width) xend = lcd_self.width - 1;
        if (ystar >= lcd_self.height) ystar = lcd_self.height - 1;
        if (yend >= lcd_self.height) yend = lcd_self.height - 1;
        lcd_fb_x0 = lcd_fb_x = xstar;
        lcd_fb_y0 = lcd_fb_y = ystar;
        lcd_fb_x1 = xend;
        lcd_fb_y1 = yend;
        return;
    }

    uint8_t databuf[4] = {0,0,0,0};
    databuf[0] = xstar >> 8;
    databuf[1] = 0xFF & xstar;
    databuf[2] = xend >> 8;
    databuf[3] = 0xFF & xend;
    lcd_write_cmd(lcd_self.setxcmd);
    lcd_write_data(databuf,4);

    databuf[0] = ystar >> 8;
    databuf[1] = 0xFF & ystar;
    databuf[2] = yend >> 8;
    databuf[3] = 0xFF & yend;
    lcd_write_cmd(lcd_self.setycmd);
    lcd_write_data(databuf,4);

    lcd_write_cmd(lcd_self.wramcmd);    /* 开始写入GRAM */
}   

/**
 * @brief Lcd clear. 已实现分块发送
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_clear(uint16_t color)
{
    uint16_t i, j;
    uint8_t data[2] = {0};

    data[0] = color >> 8;
    data[1] = color;
    
    lcd_set_window(0, 0, lcd_self.width - 1, lcd_self.height - 1);

    for(j = 0; j < LCD_BUF_SIZE / 2; j++)
    {
        lcd_buf[j * 2] =  data[0];
        lcd_buf[j * 2 + 1] =  data[1];
    }

    for(i = 0; i < (LCD_TOTAL_BUF_SIZE / LCD_BUF_SIZE); i++)
    {
        lcd_write_data(lcd_buf, LCD_BUF_SIZE);
    }
}

/**
 * @brief Lcd fill.
 * @param sx starting horizontal coordinate.
 * @param sy starting vertical coordinate.
 * @param ex ending horizontal coordinate.
 * @param ey ending vertical coordinate.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_fill(uint16_t sx, uint16_t sy, uint16_t ex, uint16_t ey, uint16_t color)
{
    // uint16_t i;
    // uint16_t j;
    // uint16_t width;
    // uint16_t height;

    // width = ex - sx + 1;
    // height = ey - sy + 1;
    // lcd_set_window(sx, sy, ex, ey);

    // for (i = 0; i < height; i++)
    // {
    //     for (j = 0; j < width; j++)
    //     {
    //         lcd_write_data16(color);  // 每像素一次 SPI 事务
    //     }
    // }
    // lcd_set_window(sx, sy, ex, ey); // 多余的一次
    // 上面这个逐像素写的，如果是整个屏幕，每次lcd_fill要320*240 = 76800次2字节的spi事务

    // 下面这个是15360字节x10次事务 + set_window里面5次

    uint16_t width, height, rows_per_chunk, chunk_rows, pixels, i;
    if (ex < sx || ey < sy) return;

    width = ex - sx + 1;
    height = ey - sy + 1;
    /* lcd_set_window里面5次spi事务 */
    lcd_set_window(sx, sy, ex, ey);

    /* 一次最多能发多少行：LCD_BUF_SIZE/ (每行字节数) */
    rows_per_chunk = LCD_BUF_SIZE / (width * 2U);
    if (rows_per_chunk == 0){
        rows_per_chunk = 1;
    }
    if (rows_per_chunk > height){ // 行数超过要发区域的高度时
        rows_per_chunk = height;
    }

    /* 先把缓冲区填满同一种颜色 */
    pixels = (uint16_t)(rows_per_chunk * width);
    for (i = 0; i < pixels; i++){
        lcd_buf[i * 2] = (uint8_t)(color >> 8);
        lcd_buf[i * 2 + 1] = (uint8_t)(color & 0xFF);
    }

    /* 按块写入，最后一块按剩余行数发送 */
    while(height > 0){
        chunk_rows = (height < rows_per_chunk) ? height : rows_per_chunk;
        lcd_write_data(lcd_buf, (int)(chunk_rows * width * 2U));
        height -= chunk_rows;
    }
}

void lcd_framebuffer_set(uint8_t *buffer)
{
    lcd_fb = buffer;
    if (buffer != NULL){
        lcd_set_window(0,0,lcd_self.width - 1, lcd_self.height - 1);
    }
}

void lcd_framebuffer_flush(const uint8_t *buffer)
{
    if (buffer == NULL) return;

    uint8_t *saved;
    size_t total;
    size_t offset = 0;
    size_t chunk;
    
    // 总大小 = 屏幕宽高乘积 * 每个像素2bytes（RGB565）
    total = (size_t)lcd_self.width * lcd_self.height * 2U;
    saved = lcd_fb;
    lcd_fb = NULL; /* 临时切回直接写LCD模式 */

    lcd_set_window(0,0,lcd_self.width - 1, lcd_self.height - 1);
    while(offset < total){
        chunk = total - offset;
        if (chunk > LCD_BUF_SIZE){
            chunk = LCD_BUF_SIZE;
        }
        memcpy(lcd_buf, buffer + offset, chunk);
        lcd_write_data(lcd_buf, (int)chunk);
        offset += chunk;
    }
    lcd_fb = saved;
}

/**
 * @brief 将 LCD 写入窗口定位到一个像素。
 * @param xpos [in] 左上角横坐标。
 * @param ypos [in] 左上角纵坐标。
 * @retval 无。
 */
static void lcd_set_cursor(uint16_t xpos, uint16_t ypos)
{
    lcd_set_window(xpos,ypos,xpos,ypos);	
} 

/**
 * @brief 设置 LCD 的扫描方向。
 * @param dir [in] 扫描方向，取值 0～7。
 * @retval 无。
 */
static void lcd_scan_dir(uint8_t dir)
{
    uint8_t regval = 0;
    uint8_t dirreg = 0;
    uint16_t temp;

    /* 横屏时，对1963不改变扫描方向, 其他IC改变扫描方向！竖屏时1963改变方向, 其他IC不改变扫描方向 */
    if (lcd_self.dir == 1)
    {
        dir = 5;
    }

    /* 根据扫描方式 设置 0X36/0X3600 寄存器 bit 5,6,7 位的值 */
    switch (dir)
    {
        case L2R_U2D:                           /* 从左到右,从上到下 */
            regval |= (0 << 7) | (0 << 6) | (0 << 5);
            break;

        case L2R_D2U:                           /* 从左到右,从下到上 */
            regval |= (1 << 7) | (0 << 6) | (0 << 5);
            break;

        case R2L_U2D:                           /* 从右到左,从上到下 */
            regval |= (0 << 7) | (1 << 6) | (0 << 5);
            break;

        case R2L_D2U:                           /* 从右到左,从下到上 */
            regval |= (1 << 7) | (1 << 6) | (0 << 5);
            break;

        case U2D_L2R:                           /* 从上到下,从左到右 */
            regval |= (0 << 7) | (0 << 6) | (1 << 5);
            break;

        case U2D_R2L:                           /* 从上到下,从右到左 */
            regval |= (0 << 7) | (1 << 6) | (1 << 5);
            break;

        case D2U_L2R:                           /* 从下到上,从左到右 */
            regval |= (1 << 7) | (0 << 6) | (1 << 5);
            break;

        case D2U_R2L:                           /* 从下到上,从右到左 */
            regval |= (1 << 7) | (1 << 6) | (1 << 5);
            break;
    }

    dirreg = 0x36;                              /* 对绝大部分驱动IC, 由0X36寄存器控制 */
    
    uint8_t date_send[1] = {regval};
    
    lcd_write_cmd(dirreg);
    lcd_write_data(date_send,1);
    
    if (regval & 0x20) // 检查第5个bit
    {
        if (lcd_self.width < lcd_self.height)   /* 交换X,Y */
        {
            temp = lcd_self.width;
            lcd_self.width = lcd_self.height;
            lcd_self.height = temp;
        }
    }
    else
    {
        if (lcd_self.width > lcd_self.height)   /* 交换X,Y */
        {
            temp = lcd_self.width;
            lcd_self.width = lcd_self.height;
            lcd_self.height = temp;
        }
    }
    
    lcd_set_window(0, 0, lcd_self.width,lcd_self.height);
}

/**
 * @brief 设置 LCD 显示方向及宽高。
 * @param dir [in] 0 为竖屏，1 为横屏。
 * @retval 无。
 */
static void lcd_display_dir(uint8_t dir)
{
    lcd_self.dir = dir;
    
    if (lcd_self.dir == 0)                  /* 竖屏 */
    {
        lcd_self.width      = 240;
        lcd_self.height     = 320;
        lcd_self.wramcmd    = 0X2C;
        lcd_self.setxcmd    = 0X2A;
        lcd_self.setycmd    = 0X2B;
    }
    else                                    /* 横屏 */
    {
        lcd_self.width      = 320;          /* 默认宽度 */
        lcd_self.height     = 240;          /* 默认高度 */
        lcd_self.wramcmd    = 0X2C;
        lcd_self.setxcmd    = 0X2A;
        lcd_self.setycmd    = 0X2B;
    }

    lcd_scan_dir(DFT_SCAN_DIR);             /* 默认扫描方向 */
}

/**
 * @brief 通过 LCD 复位引脚执行硬件复位。
 * @retval 无。
 */
static void lcd_hard_reset(void)
{
    /* 复位显示屏 */
    LCD_RST(0);
    vTaskDelay(100);
    LCD_RST(1);
    vTaskDelay(100);
}

/**
 * @brief Lcd draw pixel.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    lcd_set_cursor(x, y);
    lcd_write_data16(color);
}

/**
 * @brief 在 LCD 上绘制直线或斜线。
 * @param x1 [in] 起点横坐标。
 * @param y1 [in] 起点纵坐标。
 * @param x2 [in] 终点横坐标。
 * @param y2 [in] 终点纵坐标。
 * @param color [in] RGB565 颜色。
 * @retval 无。
 */
// static void lcd_draw_line(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint16_t color)
// {
//     uint16_t t; 
//     int xerr = 0, yerr = 0, delta_x, delta_y, distance; 
    
//     int incx, incy, urow, ucol; 

//     delta_x = x2 - x1;                      /* 计算坐标增量 */
//     delta_y = y2 - y1; 
//     urow = x1; 
//     ucol = y1; 
    
//     if (delta_x > 0)
//     {
//         incx = 1;                           /* 设置单步方向 */
//     }
//     else if (delta_x == 0)
//     {
//         incx = 0;                           /* 垂直线 */
//     }
//     else
//     {
//         incx =-1;
//         delta_x =-delta_x;
//     } 
//     if(delta_y > 0)
//     {
//         incy = 1; 
//     }
//     else if(delta_y == 0)
//     {
//         incy = 0;                           /* 水平线 */
//     }
//     else
//     {
//         incy =-1;
//         delta_y=-delta_y;
//     } 
    
//     if( delta_x>delta_y)
//     {
//         distance = delta_x;                 /* 选取基本增量坐标轴 */
//     }
//     else
//     {
//         distance = delta_y; 
//     }
    
//     for (t = 0;t <= distance + 1;t++ )      /* 画线输出 */
//     {
//         lcd_draw_pixel(urow,ucol,color);    /* 画点 */ 
//         xerr += delta_x ; 
//         yerr += delta_y ; 
        
//         if(xerr>distance)
//         { 
//             xerr -= distance; 
//             urow += incx; 
//         } 
        
//         if (yerr > distance)
//         { 
//             yerr -= distance; 
//             ucol += incy; 
//         } 
//     } 
// }

/**
 * @brief Lcd draw hline.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param len buffer length in bytes.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_draw_hline(uint16_t x, uint16_t y, uint16_t len, uint16_t color)
{
    if ((len == 0) || (x > lcd_self.width) || (y > lcd_self.height))return;

    lcd_fill(x, y, x + len - 1, y, color);
}

/**
 * @brief Lcd draw rectangle.
 * @param x0 starting horizontal coordinate.
 * @param y0 starting vertical coordinate.
 * @param x1 ending horizontal coordinate.
 * @param y1 ending vertical coordinate.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_draw_rectangle(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,uint16_t color)
{
    if (x0 > x1 || y0 > y1) return;
    lcd_fill(x0, y0, x1, y0,color);    // 上边
    lcd_fill(x0, y0, x0, y1,color);    // 左边
    lcd_fill(x0, y1, x1, y1,color);    // 下边
    lcd_fill(x1, y0, x1, y1,color);    // 右边
}

/* 圆心位于 (radius, radius)，返回当前扫描行的左边缘横坐标。 */
/**
 * @brief 计算圆角在指定纵向距离处的横向缩进。
 * @param radius [in] 圆角半径。
 * @param distance [in] 到圆角边缘的距离。
 * @retval horizontal inset needed at the given rounded-corner distance.
 */
static uint16_t lcd_rounded_corner_inset(uint16_t radius, uint16_t distance)
{
    uint32_t radius_squared = (uint32_t)radius * radius;
    uint32_t distance_squared = (uint32_t)distance * distance;
    uint16_t dx = 0;

    while ((uint32_t)(dx + 1) * (dx + 1) + distance_squared <= radius_squared) {
        ++dx;
    }
    return radius - dx;
}

/**
 * @brief       沿当前屏幕的内边缘绘制指定颜色、线宽和半径的圆角边框
 * @param       color [in] RGB565 颜色
 * @param       thickness [in] 边框线宽，单位为像素
 * @param       radius [in] 圆角半径，单位为像素
 * @retval      无
 */
void lcd_draw_rounded_border(uint16_t color, uint8_t thickness, uint8_t radius)
{
    uint16_t width = lcd_self.width;
    uint16_t height = lcd_self.height;
    uint16_t max_radius = (width < height ? width : height) / 2;

    if (width < 2 || height < 2 || radius == 0 || thickness == 0) {
        return;
    }
    if (radius > max_radius) {
        radius = (uint8_t)max_radius;
    }
    if (thickness > radius) {
        thickness = radius;
    }

    for (uint16_t y = 0; y < radius; ++y) {
        uint16_t outer_left = lcd_rounded_corner_inset(radius, radius - y);
        uint16_t bottom_y = height - 1 - y;

        if (y < thickness) {
            lcd_fill(outer_left, y, width - 1 - outer_left, y, color);
            lcd_fill(outer_left, bottom_y, width - 1 - outer_left, bottom_y, color);
        } else {
            uint16_t inner_left = lcd_rounded_corner_inset(radius - thickness, radius - y)
                                  + thickness;
            lcd_fill(outer_left, y, inner_left - 1, y, color);
            lcd_fill(width - inner_left, y, width - 1 - outer_left, y, color);
            lcd_fill(outer_left, bottom_y, inner_left - 1, bottom_y, color);
            lcd_fill(width - inner_left, bottom_y,
                     width - 1 - outer_left, bottom_y, color);
        }
    }

    if (height > 2 * radius) {
        lcd_fill(0, radius, thickness - 1, height - 1 - radius, color);
        lcd_fill(width - thickness, radius, width - 1,
                 height - 1 - radius, color);
    }
}

/**
 * @brief Draw a circle centered at the specified LCD coordinate.
 * @param x0 starting horizontal coordinate.
 * @param y0 starting vertical coordinate.
 * @param r circle radius in pixels.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_draw_circle(uint16_t x0, uint16_t y0, uint16_t r, uint16_t color)
{
    int a, b;
    int di;
    a = 0;
    b = r;
    di = 3 - (r << 1);

    while (a <= b)
    {
        lcd_draw_pixel(x0 - b, y0 - a, color);
        lcd_draw_pixel(x0 + b, y0 - a, color);
        lcd_draw_pixel(x0 - a, y0 + b, color);
        lcd_draw_pixel(x0 - b, y0 - a, color);
        lcd_draw_pixel(x0 - a, y0 - b, color);
        lcd_draw_pixel(x0 + b, y0 + a, color);
        lcd_draw_pixel(x0 + a, y0 - b, color);
        lcd_draw_pixel(x0 + a, y0 + b, color);
        lcd_draw_pixel(x0 - b, y0 + a, color);
        a++;

        if (di < 0)
        {
            di += 4 * a + 6;
        }
        else
        {
            di += 10 + 4 * (a - b);
            b--;
        }

        lcd_draw_pixel(x0 + a, y0 + b, color);
    }
}

/**
 * @brief Lcd show char.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param chr character code.
 * @param size font size in pixels.
 * @param mode character drawing mode.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_show_char(uint16_t x, uint16_t y, uint8_t chr, uint8_t size, uint8_t mode, uint16_t color)
{
    uint8_t temp = 0,t1 = 0, t = 0;
    uint8_t *pfont = 0;
    uint8_t csize = 0;                                      /* 得到字体一个字符对应点阵集所占的字节数 */
    uint8_t sta = 0;
    uint16_t pixel = 0;
    uint16_t colortemp = 0;

    csize = (size / 8 + ((size % 8) ? 1 : 0)) * (size / 2); /* 得到字体一个字符对应点阵集所占的字节数 */
    chr = chr - ' ';                                        /* 得到偏移后的值（ASCII字库是从空格开始取模，所以-' '就是对应字符的字库） */

    if ((x > (lcd_self.width - size / 2)) || (y > (lcd_self.height - size))){
        return;
    }
    
    switch (size)
    {
        case 12:
            pfont = (uint8_t *)asc2_1206[chr];              /* 调用1206字体 */
            sta = 6;
        break;
        
        case 16:
            pfont = (uint8_t *)asc2_1608[chr];              /* 调用1608字体 */
            sta = 8;
        break;
        
        case 24:
            pfont = (uint8_t *)asc2_2412[chr];              /* 调用2412字体 */
        break;
        
        case 32:
            pfont = (uint8_t *)asc2_3216[chr];              /* 调用3216字体 */
            sta = 8;
        break;
        
        default:
            return ;
    }
    /* mode != 0，叠加模式，保持原来的逐像素逻辑不变 */
    if (mode != 0){
        lcd_set_window(x, y, x + size / 2 - 1, y + size - 1);   /* (x,y,x+8-1,y+16-1) */
        if (size != 24)
        {
            
            for (t = 0; t < csize; t++){
                temp = pfont[t];                                /* 获取字符的点阵数据 */
    
                for (t1 = 0; t1 < sta; t1++){
                    if (temp & 0x80){
                        colortemp = color;
                    }
                    lcd_write_data16(colortemp);
                    temp <<= 1;
                }
            }
        }else{
            csize = (size * 16) / 8;
            for (t = 0; t < csize; t++){
                temp = asc2_2412[chr][t];
                sta = (t % 2 == 0) ? 8 : 4;
    
                for (t1 = 0; t1 < sta; t1++)
                {
                    if(temp & 0x80)
                    {
                        colortemp = color;
                    }
                    lcd_write_data16(colortemp);
                    temp <<= 1;
                }
            }
        }
        return;
    }
    /* mode == 0:现在lcd_buf中拼出整个字符（最大32x16=512像素），占用1024字节 */
    if (size != 24){
        for (t = 0; t < csize; t++){
            temp = pfont[t];
            for (t1 = 0; t1 < sta; t1++){
                colortemp = (temp & 0x80) ? color : 0xFFFF;
                lcd_buf[pixel * 2] = (uint8_t)(colortemp >> 8);
                lcd_buf[pixel * 2 +1] = (uint8_t)(colortemp & 0xFF);
                pixel++;
                temp <<= 1;
            }
        }
    }else{
        csize = (size * 16) / 8;
        for (t = 0; t < csize; t++){
            temp = asc2_2412[chr][t];
            sta = (t % 2 == 0) ? 8 : 4;
            for (t1 = 0; t1 < sta; t1++){
                colortemp = (temp & 0x80) ? color : 0xFFFF;
                lcd_buf[pixel * 2] = (uint8_t)(colortemp >> 8);
                lcd_buf[pixel * 2 +1] = (uint8_t)(colortemp & 0xFF);
                pixel++;
                temp <<= 1;                                
            }
        }
    }
    lcd_set_window(x, y, x + size/2 - 1, y + size -1);
    lcd_write_data(lcd_buf, (int)(pixel * 2));
}

/**
 * @brief 计算 m 的 n 次方，供数字显示使用。
 * @param m [in] 底数。
 * @param n [in] 指数。
 * @retval m 的 n 次方。
 */
static uint32_t lcd_pow(uint8_t m, uint8_t n)
{
    uint32_t result = 1;

    while(n--)result *= m;

    return result;
}

/**
 * @brief Lcd show num.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param num number to display.
 * @param len buffer length in bytes.
 * @param size font size in pixels.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_show_num(uint16_t x, uint16_t y, uint32_t num, uint8_t len, uint8_t size, uint16_t color)
{
    uint8_t t, temp;
    uint8_t enshow = 0;

    for (t = 0; t < len; t++)                                               /* 按总显示位数循环 */
    {
        temp = (num / lcd_pow(10, len - t - 1)) % 10;                       /* 获取对应位的数字 */

        if (enshow == 0 && t < (len - 1))                                   /* 没有使能显示,且还有位要显示 */
        {
            if (temp == 0)
            {
                lcd_show_char(x + (size / 2)*t, y, ' ', size, 0, color);    /* 显示空格,占位 */
                continue;                                                   /* 继续下个一位 */
            }
            else
            {
                enshow = 1;                                                 /* 使能显示 */
            }

        }

        lcd_show_char(x + (size / 2)*t, y, temp + '0', size, 0, color);     /* 显示字符 */
    }
}

/**
 * @brief Lcd show xnum.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param num number to display.
 * @param len buffer length in bytes.
 * @param size font size in pixels.
 * @param mode character drawing mode.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_show_xnum(uint16_t x, uint16_t y, uint32_t num, uint8_t len, uint8_t size, uint8_t mode, uint16_t color)
{
    uint8_t t, temp;
    uint8_t enshow = 0;

    for (t = 0; t < len; t++)                                                           /* 按总显示位数循环 */
    {
        temp = (num / lcd_pow(10, len - t - 1)) % 10;                                   /* 获取对应位的数字 */

        if (enshow == 0 && t < (len - 1))                                               /* 没有使能显示,且还有位要显示 */
        {
            if (temp == 0)
            {
                if (mode & 0X80)                                                        /* 高位需要填充0 */
                {
                    lcd_show_char(x + (size / 2)*t, y, '0', size, mode & 0X01, color);  /* 用0占位 */
                }
                else
                {
                    lcd_show_char(x + (size / 2)*t, y, ' ', size, mode & 0X01, color);  /* 用空格占位 */
                }
                continue;
            }
            else
            {
                enshow = 1;                                                             /* 使能显示 */
            }
        }
        lcd_show_char(x + (size / 2)*t, y, temp + '0', size, mode & 0X01, color);
    }
}


/**
 * @brief Lcd show string.
 * @param x horizontal coordinate.
 * @param y vertical coordinate.
 * @param width display or image width.
 * @param height display or image height.
 * @param size font size in pixels.
 * @param p null-terminated text or input pointer.
 * @param color RGB565 drawing color.
 * @retval no return value.
 */
void lcd_show_string(uint16_t x, uint16_t y, uint16_t width, uint16_t height, uint8_t size, char *p, uint16_t color)
{
    uint8_t x0 = x;
    width += x;
    height += y;

    while ((*p <= '~') && (*p >= ' '))   /* 判断是不是非法字符! */
    {
        if (x >= width)
        {
            x = x0;
            y += size;
        }

        if (y >= height)break;  /* 退出 */

        lcd_show_char(x, y, *p, size, 0, color);
        x += size / 2;
        p++;
    }
}

/**
 * @brief Lcd on.
 * @retval no return value.
 */
void lcd_on(void)
{
    LCD_PWR(1);
    vTaskDelay(10);
}
/**
 * @brief Lcd off.
 * @retval no return value.
 */
void lcd_off(void)
{
    LCD_PWR(0);
    vTaskDelay(10);
}

/**
 * @brief Lcd init.
 * @retval no return value.
 */
void lcd_init(void)
{
    int cmd = 0;
    esp_err_t ret = 0;

    lcd_self.dir = 0;
    lcd_self.wr = LCD_NUM_DC;
    lcd_self.cs = LCD_NUM_CS;

    /* SPI驱动接口配置 */
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 60 * 1000 * 1000,                         /* SPI时钟 */
        .mode = 0,                                                  /* SPI模式0 */
        .spics_io_num = lcd_self.cs,                                /* SPI设备引脚 */
        .queue_size = 7,                                            /* 事务队列尺寸 7个 */
    };
    ret = spi_bus_add_device(SPI2_HOST, &devcfg, &lcd_handle);
    ESP_ERROR_CHECK(ret);

    // 这里是推挽输出，GPIO会主动驱动高、低电平。内部上拉和下拉都是弱电阻（阻值大，电流小，功耗低，驱动能力弱）
    // 主要在GPIO停止主动驱动、且对应电阻仍然启用时，为引脚提供默认电平。
    // 开启了上拉也不会让GPIO已进入输出模式就输出高电平。
    gpio_config_t gpio_init_struct = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ull << lcd_self.wr,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ret = gpio_config(&gpio_init_struct);
    ESP_ERROR_CHECK(ret);

    lcd_hard_reset();  // lcd初始化一定要先复位

        /* 初始化代码 */
#if SPI_LCD_TYPE                                                    /* 对2.4寸LCD寄存器进行设置 */
    lcd_init_cmd_t ili_init_cmds[] =
    {
        {0x11, {0}, 0x80},
        {0x36, {0x00}, 1},
        {0x3A, {0x65}, 1},
        {0X21, {0}, 0x80},
        {0x29, {0}, 0x80},
        {0, {0}, 0xff},
    };

#else                                                               /* 不为0则视为使用1.3寸SPILCD屏，那么屏幕将不会反显 */
    lcd_init_cmd_t ili_init_cmds[] =
    {
        {0x11, {0}, 0x80},
        {0x36, {0x00}, 1},
        {0x3A, {0x65}, 1},
        {0xB2, {0x0C, 0x0C, 0x00, 0x33,0x33}, 5},
        {0xB7, {0x75}, 1},
        {0xBB, {0x1C}, 1},
        {0xC0, {0x2c}, 1},
        {0xC2, {0x01}, 1},
        {0xC3, {0x0F}, 1},
        {0xC4, {0x20}, 1},
        {0xC6, {0X01}, 1},
        {0xD0, {0xA4,0xA1}, 2},
        {0xE0, {0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23}, 14},
        {0xE1, {0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23}, 14},
        {0X21, {0}, 0x80},
        {0x29, {0}, 0x80},
        {0, {0}, 0xff},
    };
#endif

    /* 循环发送设置所有寄存器 */
    while (ili_init_cmds[cmd].databytes != 0xff)
    {
        lcd_write_cmd(ili_init_cmds[cmd].cmd);
        lcd_write_data(ili_init_cmds[cmd].data, ili_init_cmds[cmd].databytes & 0x1F);
        
        if (ili_init_cmds[cmd].databytes & 0x80)
        {
            vTaskDelay(120);
        }
        
        cmd++;
    }

    lcd_display_dir(1);                                             /* 设置屏幕方向 */
    LCD_PWR(1);                    /* 开启背光，因为是液晶 */
    lcd_clear(WHITE);              /* 清屏 */
}
