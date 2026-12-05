# -*- coding: utf-8 -*-
"""Generate the project description document (DOCX) for the Backrooms assignment."""
import os
from docx import Document
from docx.shared import Cm, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.oxml.ns import qn

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")
OUT = os.path.join(ROOT, "项目说明文档.docx")

CN_FONT = "Microsoft YaHei"
EN_FONT = "Times New Roman"


def set_run_font(run, size=10.5, bold=False, color=None):
    run.font.name = EN_FONT
    run.font.size = Pt(size)
    run.font.bold = bold
    if color:
        run.font.color.rgb = RGBColor(*color)
    run._element.rPr.rFonts.set(qn("w:eastAsia"), CN_FONT)


def add_heading(doc, text, level=1):
    p = doc.add_heading(level=level)
    p.alignment = WD_ALIGN_PARAGRAPH.LEFT
    run = p.add_run(text)
    set_run_font(run, size={0: 22, 1: 16, 2: 13, 3: 11.5}.get(level, 11), bold=True,
                 color=(0x2F, 0x2F, 0x2F))
    return p


def add_para(doc, text, size=10.5, bold=False, first_indent=True, space_after=6):
    p = doc.add_paragraph()
    p.paragraph_format.line_spacing = 1.35
    p.paragraph_format.space_after = Pt(space_after)
    if first_indent:
        p.paragraph_format.first_line_indent = Cm(0.74)
    run = p.add_run(text)
    set_run_font(run, size=size, bold=bold)
    return p


def add_bullet(doc, text, size=10.5):
    p = doc.add_paragraph(style="List Bullet")
    p.paragraph_format.line_spacing = 1.3
    run = p.add_run(text)
    set_run_font(run, size=size)
    return p


def main():
    doc = Document()
    section = doc.sections[0]
    section.top_margin = Cm(2.3)
    section.bottom_margin = Cm(2.0)
    section.left_margin = Cm(2.4)
    section.right_margin = Cm(2.0)

    normal = doc.styles["Normal"]
    normal.font.name = EN_FONT
    normal.font.size = Pt(10.5)
    normal.element.rPr.rFonts.set(qn("w:eastAsia"), CN_FONT)

    # ---------- Cover ----------
    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(80)
    run = p.add_run("计算机图形图像处理上机作业")
    set_run_font(run, size=22, bold=True)

    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(10)
    run = p.add_run("第一人称低恐后室场景")
    set_run_font(run, size=26, bold=True, color=(0x7A, 0x5A, 0x20))

    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(8)
    run = p.add_run("项目说明文档")
    set_run_font(run, size=18, bold=True)

    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(60)
    run = p.add_run("姓名：____________    学号：____________\n班级：____________    日期：2026 年 11 月 28 日")
    set_run_font(run, size=12)

    p = doc.add_paragraph()
    p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.space_before = Pt(18)
    run = p.add_run("注意：下载后请填写姓名、学号、班级再提交。")
    set_run_font(run, size=11, color=(0x7A, 0x5A, 0x20))

    doc.add_page_break()

    # ---------- 1. Overview ----------
    add_heading(doc, "一、项目概述", level=1)
    add_para(doc,
             "本项目依据《计算机图形图像处理上机事项说明》完成，使用 C++ 调用 OpenGL，"
             "配合 GLFW、GLAD 与 GLM，制作一个第一人称低恐后室（Backrooms）场景。")
    add_para(doc,
             "程序每次启动都会随机生成一套连通的室内迷宫布局，包含走廊、转角、分支、"
             "死胡同以及随机起伏的坡地；场景中的地面、天花板、墙体、灯管和主要细节全部由"
             "代码生成的顶点数据构成，所有纹理均在运行时由算法生成，不使用任何外部图片、"
             "模型、贴图或音频文件。")

    add_heading(doc, "二、运行说明", level=1)
    add_bullet(doc, "开发环境：Visual Studio Community 2022（MSVC 14.44）、Windows SDK 10.0.26100、CMake 3.31.6。")
    add_bullet(doc, "打开方式：用 VS2022 打开 build/Backrooms.sln，选择 Release | x64 或 Debug | x64，生成并运行 Backrooms。")
    add_bullet(doc, "操作方式：鼠标转动视角；W / A / S / D 前 / 左 / 后 / 右移动；Shift 加速；滚轮缩放；ESC 退出。")
    add_bullet(doc, "窗口标题会周期性显示当前 FPS 与相机坐标 (x, y, z)；窗口右上角显示俯视小地图。")
    add_bullet(doc, "自动截图：在工程根目录执行 bin/Release/Backrooms.exe --tour docs/tour，可一次生成 8 张不同区域/光照条件的场景截图。")

    # ---------- 3. Technical ----------
    add_heading(doc, "三、技术实现", level=1)

    add_heading(doc, "3.1 随机布局与约束校验", level=2)
    add_para(doc,
             "地图使用 29 × 29 的网格表示，奇数坐标格作为房间/通道，偶数坐标格作为墙。"
             "程序先以随机深度优先搜索生成连通迷宫，再随机打通部分墙体形成环路与分支，"
             "随后在若干位置挖出开阔房间，使空间不只是单一宽度的窄走廊。")
    add_para(doc,
             "生成完成后会执行一套布局校验：使用 BFS 检查所有可走格是否连通，"
             "统计死胡同、岔路口、转角以及横向/纵向连续走廊段数量。若结果不满足"
             "“连通、不少于 6 段直线走廊、至少 1 个分支、至少 4 个转角、存在坡度”的条件，"
             "程序会更换随机种子重新生成，最多重试 30 次。")

    add_heading(doc, "3.2 连续高度场与上下坡", level=2)
    add_para(doc,
             "每个地图顶点（而非每个格子中心）保存一个高度值，形成连续高度场。生成时在随机"
             "可走格上叠加 1~2 个平缓坡地，高度限制在 -0.65 m ~ +0.65 m 之间。地面由四个"
             "顶点高度插值生成，墙脚也随之升降；相机每一帧用双线性插值采样脚下高度，因此"
             "可以自然地走上坡、下坡，而不会出现悬空或陷地。")

    add_heading(doc, "3.3 程序化几何与程序化纹理", level=2)
    add_para(doc,
             "地面、天花板、墙体、踢脚线、暗门、门框、通风口和缺失吊顶格全部由代码生成的"
             "三角形组成。墙体、地毯和天花板纹理在启动时由 CPU 算法生成 128 × 128 的 RGB "
             "数据并上传为 OpenGL 纹理：墙纸使用竖向条纹、随机噪声、块状污渍和竖向滴痕；"
             "地毯使用颗粒噪声、大面积污渍和拼缝；天花板使用方格、水渍和色差。")

    add_heading(doc, "3.4 渲染基线", level=2)
    add_bullet(doc, "光源：场景中分布多盏黄色荧光灯点光源，按距离衰减；每帧只将离相机最近的 16 盏传入片元着色器，保证走廊内始终有可用照明。")
    add_bullet(doc, "雾：线性雾，起始距离 5、结束距离 26，颜色为暗灰褐色，用于遮蔽远处走廊尽头。")
    add_bullet(doc, "标题显示：窗口标题每 0.5 秒刷新一次 FPS 与相机坐标。")
    add_bullet(doc, "小地图：窗口右上角绘制迷宫俯视图，黄色方块表示玩家当前位置。")
    add_bullet(doc, "着色器：顶点着色器与片元着色器均为独立的 .vert / .frag 文件，程序运行时从磁盘读取并编译，未将 GLSL 以字符串常量内联在 .cpp 中。")

    # ---------- 4. Atmosphere ----------
    add_heading(doc, "四、低恐氛围设计", level=1)
    add_para(doc,
             "本项目的低恐氛围以“熟悉但不对劲”为核心，不使用突然全屏强闪、血腥或肢体内容。"
             "各氛围元素及其设计意图如下：")

    atmosphere = [
        ("低照度暖黄荧光灯", "多盏黄色点光源，亮度随机差异，按距离衰减",
         "模拟老旧办公室/地下层的荧光灯，暖黄色让空间显得陈旧而压抑，而不是漆黑恐怖。"),
        ("坏灯管闪烁", "离玩家最近的灯管以 0.72~1.0 的强度缓慢忽明忽暗",
         "制造设备失修的不可靠感；只让近处灯管轻微闪烁，避免全屏强闪和强恐。"),
        ("线性雾 + 轻微暗角", "雾起止距离 5~26；屏幕边缘逐渐压暗",
         "让走廊尽头始终看不清，产生对未知空间的心理压力，同时增强封闭感。"),
        ("墙面水渍与滴痕", "墙纸纹理中叠加低频斑块、竖向暗纹和顶部渗水色",
         "表现潮湿、废弃和年久失修，让墙面不再像干净的演示场景。"),
        ("地毯与天花板污渍", "地毯使用大尺度噪声污渍；天花板使用水渍和色差",
         "通过不干净的表面暗示这里长期无人维护，增加“后室”特有的不适感。"),
        ("踢脚线、暗门、通风口、缺失吊顶格", "在墙脚、墙面和天花板生成深色细节几何",
         "提供“维护通道/设备空间”的暗示，让玩家怀疑墙后还有空间，增加想象空间。"),
        ("随机迷宫、死胡同与分支", "随机 DFS 迷宫 + 随机环路 + 随机房间",
         "让每次进入都失去方向感；死胡同和不规则分支制造轻微压迫，但保持可走通。"),
        ("随机上下坡", "连续高度场叠加 1~2 个平缓坡地",
         "打破“完全水平”的预期，让行走时产生轻微失衡感，同时保留大量平地便于活动。"),
    ]
    table = doc.add_table(rows=1, cols=3)
    table.style = "Table Grid"
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    headers = ["氛围元素", "实现方式", "设计意图"]
    for i, text in enumerate(headers):
        cell = table.rows[0].cells[i]
        cell.text = ""
        p = cell.paragraphs[0]
        run = p.add_run(text)
        set_run_font(run, size=10.5, bold=True)
    for name, method, intent in atmosphere:
        row = table.add_row()
        for i, text in enumerate([name, method, intent]):
            cell = row.cells[i]
            cell.text = ""
            p = cell.paragraphs[0]
            p.paragraph_format.line_spacing = 1.15
            run = p.add_run(text)
            set_run_font(run, size=9.5, bold=(i == 0))
    # column widths
    widths = [Cm(3.4), Cm(5.2), Cm(7.6)]
    for row in table.rows:
        for i, w in enumerate(widths):
            row.cells[i].width = w

    # ---------- 5. Screenshots ----------
    add_heading(doc, "五、场景截图", level=1)
    add_para(doc,
             "以下截图由程序内置的自动截图模式生成，覆盖不同区域、不同光照条件和不同空间形态。")

    captions = [
        "图 1  明亮走廊：近处荧光灯照亮墙纸与地毯，远处逐渐进入雾中。",
        "图 2  长走廊纵深：连续的顶灯形成透视引导，走廊尽头不可见。",
        "图 3  开阔转角/小房间：随机房间打破窄走廊的单调感。",
        "图 4  侧向分支：通过岔路口展示迷宫的连通性。",
        "图 5  低照度走廊：灯光较暗，墙脚与地面污渍更明显。",
        "图 6  暗门与走廊：深色门板暗示墙后仍可能有空间。",
        "图 7  最暗区域：远离光源的走廊，测试低照度下的可读性。",
        "图 8  房间与立柱：开阔区域中的结构遮挡，形成空间层次。",
    ]
    images = [os.path.join(DOCS, "tour", f"view_{i:02d}.png") for i in range(1, 9)]
    for idx in range(0, 8, 2):
        table = doc.add_table(rows=1, cols=2)
        table.alignment = WD_TABLE_ALIGNMENT.CENTER
        for j in range(2):
            img_index = idx + j
            cell = table.rows[0].cells[j]
            cell.text = ""
            p = cell.paragraphs[0]
            p.alignment = WD_ALIGN_PARAGRAPH.CENTER
            if os.path.exists(images[img_index]):
                run = p.add_run()
                run.add_picture(images[img_index], width=Cm(7.4))
            cap = cell.add_paragraph()
            cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
            cap.paragraph_format.space_after = Pt(8)
            run = cap.add_run(captions[img_index])
            set_run_font(run, size=8.5, color=(0x55, 0x55, 0x55))

    # ---------- 6. Structure ----------
    add_heading(doc, "六、工程结构", level=1)
    structure_lines = [
        "CMakeLists.txt：工程构建脚本，负责编译 main.cpp、Scene.cpp、glad.c 并复制 shaders。",
        "src/main.cpp：窗口、输入、主循环、第一人称移动、碰撞检测和截图模式入口。",
        "src/Scene.h / Scene.cpp：随机迷宫、连续高度场、程序化网格与贴图、灯光、小地图和截图视角。",
        "src/Shader.h：教师提供的着色器工具类，负责从磁盘读取并编译 .vert/.frag。",
        "src/Camera.h：教师提供的第一人称相机类，提供 WASD、鼠标视角和缩放接口。",
        "shaders/：场景、纯色细节和小地图的顶点/片元着色器文件。",
        "OpenGL/：GLFW、GLAD、GLM 的头文件和 glfw3.lib / glfw3d.lib。",
        "docs/tour/：自动截图模式生成的 8 张 1280×720 场景截图。",
    ]
    for line in structure_lines:
        add_bullet(doc, line)

    # ---------- 7. Limitations ----------
    add_heading(doc, "七、已知限制与改进方向", level=1)
    add_bullet(doc, "当前低恐氛围以灯光、雾、污渍和暗角为主，后续可继续增加远景剪影、灯光故障区域和空间叙事细节。")
    add_bullet(doc, "当前场景几何为规则网格，后续可加入更多不规则房间轮廓、门洞和可交互元素。")
    add_bullet(doc, "自动截图模式目前输出 PPM，提交前可用图片工具批量转成 PNG；docs/tour 中已附转换后的 PNG。")

    doc.save(OUT)
    print("saved", OUT)


if __name__ == "__main__":
    main()
