<!--
  Copyright (c) 2026 riceplus <https://github.com/riceplus>
  Licensed under the GNU GPL version 3 (or any later version).
  See LICENSE for details.
-->

# CuteCom 中文版安装说明

## 系统要求

- Linux（x86_64）
- Qt 5.15+ 运行时库（`libQt5Core.so.5`、`libQt5Gui.so.5`、`libQt5Widgets.so.5`、`libQt5SerialPort.so.5`、`libQt5Network.so.5`）
- （可选）构建时需要：CMake 3.5+、GCC/G++、Qt5 开发头文件（`qtbase5-dev`、`libqt5serialport5-dev`）

---

## 方式一：使用预编译二进制（推荐）

1. 解压 `cutecom-patched.tar.gz`：
   ```bash
   tar xzf cutecom-patched.tar.gz
   cd cutecom-patched
   ```

2. 替换系统版本：
   ```bash
   sudo cp build/cutecom /usr/bin/cutecom
   sudo cp cutecom_zh_CN.qm /usr/bin/
   ```

3. 直接运行：
   ```bash
   cutecom
   ```

---

## 方式二：从源码编译

### 安装构建依赖

**Ubuntu/Debian：**
```bash
sudo apt install cmake g++ qtbase5-dev libqt5serialport5-dev
```

**Fedora/RHEL：**
```bash
sudo dnf install cmake gcc-c++ qt5-qtbase-devel qt5-qtserialport-devel
```

**Arch Linux：**
```bash
sudo pacman -S cmake gcc qt5-base qt5-serialport
```

### 编译

```bash
tar xzf cutecom-patched.tar.gz
cd cutecom-patched
mkdir build && cd build
cmake .. -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

### 安装

```bash
sudo make install
```

这会安装 `cutecom` 可执行文件到 `/usr/bin/`，`cutecom_zh_CN.qm` 翻译文件也会同目录。

---

## 方式三：不替换系统版本（共存）

如果想保留原版 `cutecom`，可以将中文版安装到其他目录：

```bash
mkdir build && cd build
cmake .. -DCMAKE_INSTALL_PREFIX=/opt/cutecom-zh -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
make install
```

运行：
```bash
/opt/cutecom-zh/bin/cutecom
```

---

## 更新翻译（可选）

如果需要修改或补充翻译：

```bash
# 安装 lupdate/lrelease 工具
sudo apt install qttools5-dev-tools

# 修改 cutecom_zh_CN.ts（可用 Qt Linguist 或文本编辑器）
linguist cutecom_zh_CN.ts

# 重新编译翻译文件
lrelease cutecom_zh_CN.ts
```

---

## 常见问题

### 中文显示为方框或乱码
确保系统安装了中文字体：
```bash
sudo apt install fonts-noto-cjk
```

### 启动报 "QSocketNotifier: Can only be used with threads started with QThread"
这是 Qt 在无图形环境下的正常警告，不影响使用。

### 安装后界面仍是英文
确认 `cutecom_zh_CN.qm` 与可执行文件在同一目录。如果使用包管理器的版本，可能需要手动复制：
```bash
sudo cp cutecom_zh_CN.qm /usr/bin/
```
