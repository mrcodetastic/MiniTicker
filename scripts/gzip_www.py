import gzip
import os
import shutil

Import("env")

FS_TARGETS = {"buildfs", "uploadfs", "uploadfsota"}
GZIP_EXTS = {".html", ".css", ".js", ".svg"}


def stage_gzipped_data():
    if not (FS_TARGETS & set(COMMAND_LINE_TARGETS)):
        return

    src_dir = env.subst("$PROJECT_DATA_DIR")
    if not os.path.isdir(src_dir):
        return

    build_dir = env.subst("$BUILD_DIR")
    staged_dir = os.path.join(build_dir, "data_gz")
    if os.path.exists(staged_dir):
        shutil.rmtree(staged_dir)
    os.makedirs(staged_dir, exist_ok=True)

    raw_total = 0
    gz_total = 0

    for root, _, files in os.walk(src_dir):
        rel_root = os.path.relpath(root, src_dir)
        dst_root = staged_dir if rel_root == "." else os.path.join(staged_dir, rel_root)
        os.makedirs(dst_root, exist_ok=True)

        for fname in files:
            src_path = os.path.join(root, fname)
            ext = os.path.splitext(fname)[1].lower()
            if ext in GZIP_EXTS:
                dst_path = os.path.join(dst_root, fname + ".gz")
                with open(src_path, "rb") as f_in:
                    raw = f_in.read()
                with open(dst_path, "wb") as f_out:
                    with gzip.GzipFile(filename="", mode="wb", fileobj=f_out, compresslevel=9, mtime=0) as gz:
                        gz.write(raw)
                raw_total += len(raw)
                gz_total += os.path.getsize(dst_path)
            else:
                shutil.copy2(src_path, os.path.join(dst_root, fname))

    env.Replace(PROJECT_DATA_DIR=staged_dir)
    print(f"[gzip_www] Staged LittleFS web assets: {raw_total} B -> {gz_total} B (.gz)")


stage_gzipped_data()
