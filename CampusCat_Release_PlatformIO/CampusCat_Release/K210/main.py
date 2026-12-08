#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#  文件名：4.6_Object_Detect.py
#  版本：V2.0
#  author: zhulin
# 说明：CanMv K210 YOLO模型物体识别实验
#####################################################
import sensor, image, time, lcd
from maix import KPU
import gc
from fpioa_manager import fm
from machine import UART

# CampusCat SD boot: /sd/main.py, original model at /sd/voc20_detect.kmodel.
# P7/TX -> ESP32 GPIO19/RX; one-way, 115200 8N1.
CAT_CLASS = 7
CAT_MIN_FRAMES = 3
STATUS_INTERVAL_MS = 200
fm.register(7, fm.fpioa.UART1_TX, force=True)
cat_uart = UART(UART.UART1, 115200, 8, None, 1)

lcd.init()                          # 初始化LCD显示屏
sensor.reset()                      # 复位并初始化摄像头
sensor.set_pixformat(sensor.RGB565) # 设置摄像头输出格式为 RGB565
sensor.set_framesize(sensor.QVGA)   # 设置摄像头输出大小为 QVGA (320x240)
sensor.skip_frames(time = 1000)     # 等待摄像头稳定
clock = time.clock()                # 创建一个clock对象，用来计算帧率

#检测模型需要320*256图输入，这里初始化一个image
od_img = image.Image(size=(320,256))

anchor = (1.3221, 1.73145, 3.19275, 4.00944, 5.05587, 8.09892, 9.47112, 4.84053, 11.2364, 10.0071)
# 创建一个kpu对象
kpu = KPU()
print("ready load model")
# 加载模型
#kpu.load_kmodel(0x300000, 1536936)  # 我们需要把kmodel模型烧入到0x300000的位置，1536936为模型的大小，我们可以通过查看文件属性可以得到；
kpu.load_kmodel("/sd/voc20_detect.kmodel")
# yolo2初始化
kpu.init_yolo2(anchor, anchor_num=5, img_w=320, img_h=240, net_w=320 , net_h=256 ,layer_w=10 ,layer_h=8, threshold=0.5, nms_value=0.2, classes=20)

cat_frames = 0
last_cat_state = None
last_cat_tx = time.ticks_ms()
while True:
    clock.tick()                        # 更新计算帧率的clock
    img = sensor.snapshot()             # 拍照，获取一张图像
    a = od_img.draw_image(img, 0,0)     # 将img图像写到od_img图像的坐标（0,0）位置处
    gc.collect()
    od_img.pix_to_ai()                  # 对rgb565的image生成ai运算需要的r8g8b8格式存储
    kpu.run_with_output(od_img)         # 对输入图像进行kpu运算
    dect = kpu.regionlayer_yolo2()      # yolo2后处理
    fps = clock.fps()                   # 获取帧率

    # Report a live status, not a command to dispense. Refresh while inference is running.
    found_cat = False
    if dect:
        for box in dect:
            if box[4] == CAT_CLASS:
                found_cat = True
                break
    if found_cat:
        if cat_frames < CAT_MIN_FRAMES:
            cat_frames += 1
    else:
        cat_frames = 0
    cat_present = cat_frames >= CAT_MIN_FRAMES
    now = time.ticks_ms()
    if cat_present != last_cat_state or time.ticks_diff(now, last_cat_tx) >= STATUS_INTERVAL_MS:
        cat_uart.write(b"CAT:1\n" if cat_present else b"CAT:0\n")
        last_cat_state = cat_present
        last_cat_tx = now

    # 模型仍输出 20 类，只记录和显示猫，不创建额外的检测列表。
    if found_cat:
        for box in dect:
            if box[4] != CAT_CLASS:
                continue
            img.draw_rectangle(box[0], box[1], box[2], box[3], color=(0, 255, 0))
            img.draw_string(box[0], box[1], "cat", color=(0, 255, 0), scale=1.5)

    a = img.draw_string(0, 0, "%2.1ffps" %(fps), color=(0, 60, 128), scale=1.0)
    lcd.display(img)
    gc.collect()

# 创建的kpu对象去初始化，释放模型内存
kpu.deinit()
