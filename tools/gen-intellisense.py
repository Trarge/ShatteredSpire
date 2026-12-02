#!/usr/bin/env python3
"""从 CMake 生成的 .vcxproj 里提取真实编译参数，生成 .vscode/c_cpp_properties.json。

为什么需要它：
    MSVC 的 include 路径来自 CMake 生成的 .vcxproj，而 VS Code 的 IntelliSense 是另一套
    语言服务器，默认并不知道这些路径 —— 于是 cocos2d.h 展开后的大量第三方头文件
    （ft2build.h / curl/curl.h / png.h ...）全都标红，但真正编译却能通过。

    本脚本把 .vcxproj 里的 AdditionalIncludeDirectories / PreprocessorDefinitions 原样搬给
    IntelliSense，保证「编辑器的理解」与「编译器的行为」一致。

用法:
    python tools/gen-intellisense.py                # 读 build/ShatteredSpire.vcxproj
    python tools/gen-intellisense.py --config Debug # 用 Debug 配置的宏
"""

import argparse
import json
import os
import re
import sys
import xml.etree.ElementTree as ET

NS = {"msb": "http://schemas.microsoft.com/developer/msbuild/2003"}


def find_element(root, tag):
    """兼容带/不带 msbuild 命名空间两种写法。"""
    for el in root.iter():
        if el.tag.split("}")[-1] == tag:
            return el
    return None


def parse_group(vcxproj, configuration):
    tree = ET.parse(vcxproj)
    root = tree.getroot()

    wanted = "%s|Win32" % configuration
    chosen = None
    fallback = None
    for el in root.iter():
        if el.tag.split("}")[-1] != "ItemDefinitionGroup":
            continue
        cond = el.get("Condition", "")
        if wanted in cond:
            chosen = el
            break
        if "Win32" in cond and fallback is None:
            fallback = el

    group = chosen if chosen is not None else fallback
    if group is None:
        raise SystemExit("在 %s 中找不到 Win32 的 ItemDefinitionGroup" % vcxproj)

    # 同一个 ItemDefinitionGroup 里可能有多个 <ClCompile>（CMake 会为预编译头等场景
    # 重复输出一组属性），取并集才能得到完整集合 —— 只看第一个会漏掉 freetype/curl 等。
    includes, defines = [], []
    for child in group:
        if child.tag.split("}")[-1] != "ClCompile":
            continue
        for prop in child:
            tag = prop.tag.split("}")[-1]
            if tag == "AdditionalIncludeDirectories":
                for item in split_items(prop.text or ""):
                    if item not in includes:
                        includes.append(item)
            elif tag == "PreprocessorDefinitions":
                for item in split_items(prop.text or ""):
                    if item not in defines:
                        defines.append(item)

    # 补充：ResourceCompile / Midl 等节里带着引擎的“全量” include 集合
    # （含 freetype2、curl、png 等第三方目录）。放在主集合之后，保证解析顺序仍以
    # 编译器给 ClCompile 的顺序优先，同时让打开引擎源码时也不误报。
    extras = []
    for el in root.iter():
        tag = el.tag.split("}")[-1]
        if tag not in ("ResourceCompile", "Midl"):
            continue
        for prop in el:
            if prop.tag.split("}")[-1] == "AdditionalIncludeDirectories":
                for item in split_items(prop.text or ""):
                    if item not in includes and item not in extras:
                        extras.append(item)

    return includes + extras, defines


def split_items(text):
    out = []
    for raw in text.replace("\n", "").split(";"):
        item = raw.strip()
        if not item or item.startswith("%(") or item.startswith("$("):
            continue
        out.append(item)
    return out


def normalise(path, workspace):
    path = path.replace("\\", "/").rstrip("/")
    path = os.path.normpath(path).replace("\\", "/")
    # 工作区内的路径改写为 ${workspaceFolder}，便于跨机器/提交到仓库
    ws = workspace.replace("\\", "/").rstrip("/")
    if path.lower().startswith(ws.lower()):
        rest = path[len(ws):].lstrip("/")
        return "${workspaceFolder}" + ("/" + rest if rest else "")
    return path


def expand(path, workspace):
    return path.replace("${workspaceFolder}", workspace)


def find_cl_compiler(workspace):
    """定位 32 位目标用的 cl.exe（VS 生成器不会把 CMAKE_CXX_COMPILER 写进 CMakeCache）。

    优先用 vswhere 找已安装的 VS，取最高版本工具集下的 Hostx64\\x86\\cl.exe；
    找不到再退回扫描默认安装路径。
    """
    candidates = []
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    installs = []
    if os.path.isfile(vswhere):
        try:
            import subprocess
            out = subprocess.run([vswhere, "-latest", "-products", "*", "-property", "installationPath"],
                                 capture_output=True, text=True, timeout=30)
            installs = [p.strip() for p in out.stdout.splitlines() if p.strip()]
        except Exception:
            installs = []
    if not installs:
        for base in (r"C:\Program Files\Microsoft Visual Studio",
                     r"C:\Program Files (x86)\Microsoft Visual Studio"):
            if os.path.isdir(base):
                for major in os.listdir(base):
                    for edition in os.listdir(os.path.join(base, major)) or [""]:
                        p = os.path.join(base, major, edition)
                        if os.path.isdir(p):
                            installs.append(p)

    for install in installs:
        tools = os.path.join(install, "VC", "Tools", "MSVC")
        if not os.path.isdir(tools):
            continue
        for version in sorted(os.listdir(tools), reverse=True):
            for arch in (os.path.join("bin", "Hostx64", "x86"), os.path.join("bin", "Hostx86", "x86")):
                cl = os.path.join(tools, version, arch, "cl.exe")
                if os.path.isfile(cl):
                    candidates.append(cl)
    return candidates[0] if candidates else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", default="Release", choices=["Debug", "Release"])
    ap.add_argument("--build-dir", default="build")
    ap.add_argument("--out", default=os.path.join(".vscode", "c_cpp_properties.json"))
    args = ap.parse_args()

    workspace = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    vcxproj = os.path.join(workspace, args.build_dir, "ShatteredSpire.vcxproj")
    if not os.path.isfile(vcxproj):
        raise SystemExit("找不到 %s，请先构建一次（build.ps1）" % vcxproj)

    includes, defines = parse_group(vcxproj, args.config)

    include_paths, missing = [], []
    for inc in includes:
        p = normalise(inc, workspace)
        real = expand(p, workspace)
        if not os.path.isdir(real):
            missing.append(real)
            continue
        if p not in include_paths:
            include_paths.append(p)

    # IntelliSense 需要干净的定义（去掉 CMAKE_INTDIR 这类构建目录相关项）
    defines = [d for d in defines if not d.startswith("CMAKE_INTDIR")]
    defines = [d.replace('\\"', '"') for d in defines]
    defines = sorted(set(defines))

    compiler = ""
    cache = os.path.join(workspace, args.build_dir, "CMakeCache.txt")
    if os.path.isfile(cache):
        with open(cache, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                if line.startswith("CMAKE_CXX_COMPILER:"):
                    compiler = line.split("=", 1)[1].strip().replace("\\", "/")
                    break
    if not compiler or not os.path.isfile(compiler):
        compiler = find_cl_compiler(workspace).replace("\\", "/")

    config = {
        "name": "Win32",
        "includePath": include_paths,
        "defines": defines,
        "cStandard": "c11",
        "cppStandard": "c++14",
        "intelliSenseMode": "windows-msvc-x86",
        "browse": {
            "path": [
                "${workspaceFolder}/Classes",
                "${workspaceFolder}/coco2d-x/cocos",
            ],
            "limitSymbolsToIncludedHeaders": True,
            "databaseFilename": "${workspaceFolder}/.vscode/.browse.vc.db",
        },
    }
    if compiler and os.path.isfile(compiler):
        config["compilerPath"] = compiler

    payload = {"version": 4, "configurations": [config]}

    out_path = os.path.join(workspace, args.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(payload, fh, indent=4, ensure_ascii=False)
        fh.write("\n")

    print("生成 %s" % out_path)
    print("  config    : %s|Win32" % args.config)
    print("  include   : %d 个目录" % len(include_paths))
    print("  defines   : %d 个宏" % len(defines))
    if compiler:
        print("  compiler  : %s" % compiler)
    if missing:
        print("  ! 跳过 %d 个不存在的目录：" % len(missing))
        for m in missing:
            print("      %s" % m)
    print("\n提示：VS Code 中执行 “C/C++: Reset IntelliSense Database” 或重载窗口后生效。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
