#!/usr/bin/env python3
"""Bootstrap cocos2d-x 3.17.2 into ./coco2d-x (engine sources + third-party binaries).

Why a script: the engine is ~220 MB and is excluded from VCS (.gitignore).
Running this file reproduces exactly the tree this project was configured with:

    coco2d-x/                 cocos2d-x 3.17.2 sources (tag cocos2d-x-3.17.2)
    coco2d-x/external/        v3-deps-158 third-party prebuilt libs + headers
    coco2d-x/tools/fbx-conv/  moved out of the deps bundle (as download-deps.py does)

Usage:
    python tools/bootstrap-engine.py [--engine-dir coco2d-x] [--force]

Requires a Python whose ssl module works (standard CPython does).
"""

import argparse
import json
import os
import shutil
import sys
import tempfile
import time
import urllib.request
import zipfile

# 引擎版本钉死在这里；CMakeLists.txt 通过 coco2d-x/.engine-version 校验一致性。
ENGINE_VERSION = "3.17.2"
SOURCE_URL = "https://codeload.github.com/cocos2d/cocos2d-x/zip/refs/tags/cocos2d-x-%s" % ENGINE_VERSION
DEPS_FALLBACK = "https://github.com/cocos2d/cocos2d-x-3rd-party-libs-bin/archive/v3-deps-158.zip"

# GitHub 在国内经常连不上。这里给出「镜像前缀」候选，download() 会按顺序尝试：
#   1) 环境变量 SP_GH_MIRROR 指定的镜像（例如 https://ghfast.top）
#   2) 直连 GitHub
#   3) 内置的公共加速镜像
# 镜像规则：把完整 GitHub URL 拼在镜像域名后面即可。
MIRROR_FALLBACKS = [
    "https://ghfast.top/",
    "https://gh-proxy.com/",
    "https://ghproxy.net/",
]


def log(msg):
    print("[bootstrap] " + msg, flush=True)


def candidates(url):
    """按优先级给出同一份资源的所有可下载地址。"""
    seen = set()
    out = []
    custom = os.environ.get("SP_GH_MIRROR", "").strip().rstrip("/")
    if custom:
        out.append(custom + "/" + url)
    out.append(url)
    for base in MIRROR_FALLBACKS:
        out.append(base.rstrip("/") + "/" + url)
    for item in out:
        if item not in seen:
            seen.add(item)
            yield item


def download(url, dest):
    """依次尝试直连与镜像，第一个成功的写到 dest。"""
    errors = []
    for candidate in candidates(url):
        try:
            _download_one(candidate, dest)
            return
        except Exception as exc:  # 网络错误、超时、404 都换下一个镜像
            errors.append("%s -> %s" % (candidate, exc))
            log("  failed: %s" % exc)
    raise RuntimeError("all mirrors failed:\n  " + "\n  ".join(errors))


def _download_one(url, dest):
    log("downloading %s" % url)
    req = urllib.request.Request(url, headers={"User-Agent": "bootstrap-engine"})
    with urllib.request.urlopen(req, timeout=120) as resp, open(dest + ".part", "wb") as out:
        total = int(resp.headers.get("Content-Length") or 0)
        done = 0
        while True:
            chunk = resp.read(1 << 20)
            if not chunk:
                break
            out.write(chunk)
            done += len(chunk)
            if total:
                pct = done * 100 // total
                print("\r  %d%% (%d/%d MB)" % (pct, done >> 20, total >> 20), end="", flush=True)
        print()
    os.replace(dest + ".part", dest)
    log("  -> %d MB" % (os.path.getsize(dest) >> 20))


def extract_zip(path, dest, strip_top=True):
    with zipfile.ZipFile(path) as zf:
        names = zf.namelist()
        prefix = ""
        if strip_top:
            top = {n.split("/")[0] for n in names if n}
            if len(top) == 1:
                prefix = top.pop() + "/"
        for name in names:
            if not name.startswith(prefix) or name.endswith("/"):
                continue
            target = os.path.join(dest, name[len(prefix):])
            os.makedirs(os.path.dirname(target), exist_ok=True)
            with zf.open(name) as src, open(target, "wb") as out:
                shutil.copyfileobj(src, out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine-dir", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "coco2d-x"))
    parser.add_argument("--force", action="store_true", help="wipe an existing engine dir first")
    args = parser.parse_args()

    engine_dir = os.path.abspath(args.engine_dir)

    if os.path.isdir(os.path.join(engine_dir, "cocos")) and not args.force:
        log("engine already present at %s (use --force to redo)" % engine_dir)
        return 0

    if args.force and os.path.isdir(engine_dir):
        log("removing %s" % engine_dir)
        shutil.rmtree(engine_dir)

    tmp = tempfile.mkdtemp(prefix="cocos-bootstrap-")
    try:
        src_zip = os.path.join(tmp, "cocos2d-x-3.17.2.zip")
        download(SOURCE_URL, src_zip)

        os.makedirs(engine_dir, exist_ok=True)
        log("extracting engine sources")
        extract_zip(src_zip, engine_dir)

        # the dependency bundle to fetch is declared by the engine itself
        config_path = os.path.join(engine_dir, "external", "config.json")
        deps_url = DEPS_FALLBACK
        deps_version = DEPS_FALLBACK.rsplit("/", 1)[-1][:-4]  # "v3-deps-158"
        if os.path.isfile(config_path):
            with open(config_path) as fh:
                cfg = json.load(fh)
            if cfg.get("repo_parent") and cfg.get("repo_name") and cfg.get("version"):
                deps_version = cfg["version"]
                deps_url = "%s%s/archive/%s.zip" % (cfg["repo_parent"], cfg["repo_name"], cfg["version"])

        deps_zip = os.path.join(tmp, "deps.zip")
        download(deps_url, deps_zip)

        log("extracting third-party dependencies into external/")
        extract_zip(deps_zip, os.path.join(engine_dir, "external"))

        # download-deps.py moves fbx-conv out of external/ into tools/
        fbx_src = os.path.join(engine_dir, "external", "fbx-conv")
        if os.path.isdir(fbx_src):
            fbx_dst = os.path.join(engine_dir, "tools", "fbx-conv")
            if os.path.isdir(fbx_dst):
                shutil.rmtree(fbx_dst)
            shutil.move(fbx_src, fbx_dst)

        # 版本标记：CMakeLists.txt 会读取它并校验引擎版本是否与工程要求一致
        marker = os.path.join(engine_dir, ".engine-version")
        with open(marker, "w", encoding="utf-8", newline="\n") as fh:
            fh.write("engine=%s\n" % ENGINE_VERSION)
            fh.write("deps=%s\n" % deps_version)
            fh.write("source=%s\n" % SOURCE_URL)
            fh.write("installed_at=%s\n" % time.strftime("%Y-%m-%d"))

        log("done -> %s" % engine_dir)
        log("engine=%s  deps=%s" % (ENGINE_VERSION, deps_version))
        log("next: powershell -ExecutionPolicy Bypass -File build.ps1")
        return 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
