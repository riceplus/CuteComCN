<!--
  Copyright (c) 2026 riceplus <https://github.com/riceplus>
  Licensed under the GNU GPL version 3 (or any later version).
  See LICENSE for details.
-->

# CuteCom 中文 UTF-8 修复 & ANSI 颜色解析 & 中文化

## 概述

本补丁在 cutecom 原版 v0.50.0 基础上做了三大改动：

1. **UTF-8 中文显示修复** — 解决串口接收到的中文显示为 `<0xNN>` 或 `���` 的问题
2. **ANSI 颜色解析** — 解析 SGR 转义序列，让彩色串口输出（如 RT-Thread 日志）在终端中正确渲染
3. **界面中文化** — 将全部 ~228 条 UI 字符串翻译为简体中文

---

## 改动详情

### 1. `datadisplay.cpp` / `datadisplay.h` — UTF-8 显示修复

#### 问题 1：逐字节 `isprint()` 导致中文不可见

原 `constructDisplayLine()` 使用 `isprint(b)` 逐个字节判断是否可打印。UTF-8 多字节序列中每个字节 > 0x7F，`isprint()` 均返回 false，导致每个字节都被显示为 `<0xNN>` 转义形式。

**修复**：将逐字节循环改为先用 `QString::fromUtf8()` 将字节数组完整解码为 Unicode `QString`，再用 `QChar::isPrint()` 逐字符判断。控制字符（`\r`、`\n`、`\t`）和 `<break>`（空字节）处理逻辑保持不变。

```cpp
QByteArray seg = inData.mid(start, i - start);
QString decoded = QString::fromUtf8(seg);
for (int k = 0; k < decoded.size(); ++k) {
    QChar c = decoded.at(k);
    ushort code = c.unicode();
    if (c.isPrint()) {
        line.data += c;
    } else {
        line.data += QStringLiteral("<0x%1>").arg(code, 4, 16, QChar('0'));
    }
}
```

#### 问题 2：跨数据块边界 UTF-8 序列被截断

串口数据以不定长数据块到达（~70ms 定时刷新），一个中文字符的 3 个 UTF-8 字节可能被拆分到两次 `constructDisplayLine()` 调用中，导致每块解码时出现 U+FFFD（替换字符 `�`）。

**修复**：在 `displayData()` 中添加跨块 UTF-8 边界拼接逻辑：

- 新增成员 `QByteArray m_utf8LeftOver`（`datadisplay.h`）
- 每次收到数据时，先将上一块留下的残缺字节拼接到当前数据前
- 检查末尾是否有不完整的 UTF-8 多字节序列（有开头字节但缺少后续字节）
- 如果有，截下残缺字节存入 `m_utf8LeftOver`，只把完整部分传给 `constructDisplayLine()`
- 检测算法：从末尾反向遍历 continuation byte（0x80-0xBF），找到序列开头字节，计算期望字节数，与实际长度比较

### 2. `main.cpp` — 添加翻译加载

添加 `QTranslator` 加载逻辑，自动读取程序同目录下的 `cutecom_zh_CN.qm` 翻译文件。

```cpp
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

QTranslator appTranslator;
appTranslator.load(QStringLiteral("cutecom_zh_CN.qm"),
                   QApplication::applicationDirPath());
a.installTranslator(&appTranslator);
```

### 3. `ctrlcharacterspopup.cpp` — 编译修复

Qt 5.15 中 `QPainterPath` 不再被 `QPainter` 隐式包含，添加显式 `#include <QPainterPath>`。

### 4. `CMakeLists.txt` — 安装翻译文件

添加安装规则，将 `cutecom_zh_CN.qm` 复制到可执行文件同目录：

```cmake
install(FILES ${CMAKE_SOURCE_DIR}/cutecom_zh_CN.qm DESTINATION ${binInstallDir})
```

### 5. `cutecom_zh_CN.ts` / `cutecom_zh_CN.qm` — 中文翻译

- 用 `lupdate` 从源码 `.cpp` 和 `.ui` 文件提取全部 228 条可翻译字符串
- 逐条翻译为简体中文，涵盖菜单、按钮、标签、提示信息、对话框等
- 用 `lrelease` 编译为二进制的 `.qm` 文件

### 6. `CuteCom.pro` — lupdate 支持

添加 `.pro` 文件供 `lupdate` 工具提取字符串使用（非核心构建文件）。

---

### 7. `datadisplay.cpp` / `datadisplay.h` — ANSI 颜色解析

#### 问题

RT-Thread 等嵌入式系统的串口日志使用 ANSI SGR 转义序列（如 `ESC[32m` 绿色、`ESC[0m` 重置）来标记日志级别。Cutecom 原版不解析这些序列，将 ESC 字符显示为 `<0x001b>`，其后参数（`[32m` 等）作为普通文本显示，造成视觉干扰。

#### 修复

在 `constructDisplayLine()` 字符循环中添加 ANSI CSI 序列解析器：

- 检测 U+001B (ESC) 字符，跳过整个 `ESC[<params>m` 序列
- 解析 SGR 参数（颜色、粗体），实时更新 `QTextCharFormat`
- 新增 `TextSegment` 结构体，替代单一 `QString` 存储渲染文本：每个文本片段携带独立的格式信息
- `displayDataFromBuffer()` 按 `TextSegment.format` 逐段调用 `QTextCursor::insertText()` 实现彩色渲染

#### 跨数据块边界处理

串口数据以不定长数据块到达，ANSI 序列同样可能被拆分到多次调用中。采用与 UTF-8 类似的方案：

- **成员 `m_ansiLeftOver`**：当输入末尾存在不完整 ANSI 序列（以 `ESC` 开头但缺失终止字母）时，截下尾部字节缓冲，下轮前置拼接
- **成员 `m_ansiFormatState`**：每次 `constructDisplayLine()` 结束时将当前格式状态写回此成员，下次调用恢复；即使一个完整序列在某数据块中解析、正文在下一数据块到达，颜色也能正确延续
- 处理顺序：先 UTF-8 截断，再 ANSI 截断，两者互不干扰

支持的 SGR 参数：

| 参数 | 效果 |
|------|------|
| 0 | 重置 |
| 1 | 粗体 |
| 22 | 正常粗细 |
| 30-37 | 标准前景色（黑、红、绿、黄、蓝、紫、青、白） |
| 38-39 | 默认前景色 |
| 40-47 | 标准背景色 |
| 49 | 默认背景色 |
| 90-97 | 亮色前景（暗灰、亮红、亮绿等） |

不支持：256 色、真彩色、斜体、下划线等（可后续扩展）。

---

## 关键文件清单

| 文件 | 改动类型 |
|------|----------|
| `datadisplay.h` | 新增成员 `m_utf8LeftOver`、`m_ansiLeftOver`、`m_ansiFormatState`；新增结构体 `TextSegment`；`DisplayLine` 增加 `segments` 字段 |
| `datadisplay.cpp` | 重写 `constructDisplayLine()` 和 `displayData()`；添加 ANSI SGR 解析器 |
| `main.cpp` | 添加 `QTranslator` 加载 |
| `ctrlcharacterspopup.cpp` | 添加缺失头文件 |
| `CMakeLists.txt` | 添加 `.qm` 安装规则 |
| `CuteCom.pro` | 新增，供 lupdate 使用 |
| `cutecom_zh_CN.ts` | 新增，翻译源文件 |
| `cutecom_zh_CN.qm` | 新增，编译后翻译文件 |
