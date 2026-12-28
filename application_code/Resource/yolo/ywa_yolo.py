# -*- coding: utf-8 -*-
"""
YWA YOLO helper script
======================
Driven by the Qt application through QProcess:
  --mode train   train a YOLO model on a YOLO-format dataset (data.yaml)
  --mode export  export a trained .pt model to .pt / .onnx (user chosen output path)
  --mode serve   persistent inference worker: reads length-prefixed JPEG frames from stdin,
                 decodes them with OpenCV (cv2) and runs YOLO predict, writes one JSON line per frame.
  --mode extract_frames  sample N frames evenly from a local video file into a folder (OpenCV/cv2).
  --mode inspect  load a .pt model once and report its class names / suggested imgsz (for importing local models).

Protocol lines written to stdout (all other library output is ignored by the Qt side):
  YWA_READY
  YWA_DET {"found": true, "class": 0, "conf": 0.93, "box": [x1, y1, x2, y2]}
  YWA_RESULT {...}
  YWA_ERROR message
"""
import argparse
import hashlib
import json
import os
import shutil
import sys


def emit(tag, payload=None):
    if payload is None:
        print("YWA_" + tag, flush=True)
    else:
        print("YWA_" + tag + " " + json.dumps(payload, ensure_ascii=False), flush=True)


def import_yolo(repo):
    if repo and os.path.isdir(repo):
        sys.path.insert(0, repo)
    from ultralytics import YOLO
    return YOLO


def apply_config_dir(config_dir):
    if config_dir:
        os.makedirs(config_dir, exist_ok=True)
        os.environ["YOLO_CONFIG_DIR"] = config_dir


def pick_device(requested):
    """解析训练 / 推理设备：传 auto（或空）时优先 NVIDIA CUDA 显卡，其次 Apple MPS，最后回退 CPU"""
    value = (requested or "auto").strip()
    if value.lower() not in ("", "auto"):
        return value
    try:
        import torch
        if torch.cuda.is_available():
            return "0"
        if getattr(torch.backends, "mps", None) is not None and torch.backends.mps.is_available():
            return "mps"
    except Exception:
        pass
    return "cpu"


def describe_device(device):
    """设备说明文字（日志里显示当前用的是显卡还是 CPU，以及为什么没用显卡）"""
    if str(device).lower() == "cpu":
        if shutil.which("nvidia-smi"):
            return "CPU（检测到 NVIDIA 显卡，但当前 PyTorch 为 CPU 版；安装 CUDA 版 PyTorch 后会自动启用显卡加速）"
        return "CPU"
    try:
        import torch
        if torch.cuda.is_available():
            index = 0
            text = str(device).replace("cuda:", "").replace("cuda", "")
            if text.strip().isdigit():
                index = int(text.strip())
            index = max(0, min(index, torch.cuda.device_count() - 1))
            return "GPU %d（%s）" % (index, torch.cuda.get_device_name(index))
    except Exception:
        pass
    return str(device)


def run_train(args):
    if not args.model or not os.path.isfile(args.model):
        emit("ERROR", "模型文件不存在: %s" % (args.model or ""))
        return 2
    if not args.data or not os.path.isfile(args.data):
        emit("ERROR", "数据集配置文件不存在: %s" % (args.data or ""))
        return 2
    os.makedirs(args.project, exist_ok=True)
    apply_config_dir(args.config_dir)
    device = pick_device(args.device)
    emit("INFO", "开始训练 model=%s data=%s" % (args.model, args.data))
    emit("INFO", "训练设备: %s" % describe_device(device))
    if str(device).lower() == "cpu":
        emit("INFO", "CPU 快速模式: 数据缓存到内存 / 关闭逐轮验证（仅训练结束验证一次）/ 单进程加载")
    else:
        emit("INFO", "GPU 加速模式: 混合精度 / 数据缓存到内存 / 每轮验证保存最优权重")
    try:
        YOLO = import_yolo(args.repo)
        model = YOLO(args.model)
    except Exception as exc:
        emit("ERROR", "无法加载基础模型: %s" % exc)
        return 1
    use_gpu = str(device).lower() != "cpu"
    try:
        results = model.train(
            data=args.data,
            epochs=args.epochs,
            imgsz=args.imgsz,
            batch=args.batch,
            device=device,
            project=args.project,
            name=args.name,
            exist_ok=True,
            plots=False,
            verbose=True,
            workers=0,          # 数据已缓存在内存，单进程加载避免 Windows 多进程启动开销
            cache=True,         # 图片缓存到内存，避免每轮重复读盘解码
            val=use_gpu,        # CPU 下跳过逐轮验证（本软件数据集的验证集与训练集相同，逐轮验证很耗时）
            deterministic=False,
        )
    except Exception as exc:
        emit("ERROR", "训练失败: %s" % exc)
        return 1
    save_dir = getattr(results, "save_dir", None) or os.path.join(args.project, args.name)
    save_dir = str(save_dir)
    best = os.path.join(save_dir, "weights", "best.pt")
    last = os.path.join(save_dir, "weights", "last.pt")
    emit("RESULT", {
        "saveDir": save_dir,
        "best": best if os.path.isfile(best) else "",
        "last": last if os.path.isfile(last) else "",
    })
    return 0


def run_export(args):
    if not args.model or not os.path.isfile(args.model):
        emit("ERROR", "模型文件不存在: %s" % (args.model or ""))
        return 2
    if not args.output:
        emit("ERROR", "未指定导出路径")
        return 2
    output = os.path.abspath(args.output)
    out_dir = os.path.dirname(output)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    apply_config_dir(args.config_dir)
    if output.lower().endswith(".pt"):
        try:
            if os.path.abspath(args.model) != output:
                shutil.copyfile(args.model, output)
        except Exception as exc:
            emit("ERROR", "导出失败: %s" % exc)
            return 1
        emit("RESULT", {"output": output})
        return 0
    if output.lower().endswith(".onnx"):
        try:
            YOLO = import_yolo(args.repo)
            model = YOLO(args.model)
            exported = model.export(format="onnx", imgsz=args.imgsz, opset=12, simplify=False)
        except Exception as exc:
            emit("ERROR", "ONNX 导出失败: %s（需要在 Python 环境中安装 onnx 包）" % exc)
            return 1
        exported = str(exported)
        if not os.path.isfile(exported):
            emit("ERROR", "ONNX 导出失败: 未生成导出文件")
            return 1
        try:
            if os.path.abspath(exported) != output:
                shutil.copyfile(exported, output)
        except Exception as exc:
            emit("ERROR", "导出文件复制失败: %s" % exc)
            return 1
        emit("RESULT", {"output": output})
        return 0
    emit("ERROR", "不支持的导出格式（仅支持 .pt / .onnx）")
    return 2


def open_video_capture(cv2, video_path, temp_dir):
    """打开视频；Windows 下 OpenCV 对中文等非 ASCII 路径可能打不开，失败时在输出目录建 ASCII 临时硬链接（或复制）再打开"""
    cap = cv2.VideoCapture(video_path)
    if cap.isOpened():
        return cap, None
    try:
        cap.release()
    except Exception:
        pass
    try:
        import uuid
        ext = os.path.splitext(video_path)[1]
        tmp_path = os.path.join(temp_dir, "ywa_src_%s%s" % (uuid.uuid4().hex[:10], ext))
        try:
            os.link(video_path, tmp_path)
        except Exception:
            shutil.copyfile(video_path, tmp_path)
        cap2 = cv2.VideoCapture(tmp_path)
        if cap2.isOpened():
            return cap2, tmp_path
        cap2.release()
        try:
            os.remove(tmp_path)
        except Exception:
            pass
    except Exception:
        pass
    return None, None


def run_extract_frames(args):
    if not args.video or not os.path.isfile(args.video):
        emit("ERROR", "视频文件不存在: %s" % (args.video or ""))
        return 2
    if not args.out:
        emit("ERROR", "未指定输出文件夹")
        return 2
    try:
        import cv2
    except Exception as exc:
        emit("ERROR", "缺少 OpenCV(cv2): %s" % exc)
        return 1
    try:
        os.makedirs(args.out, exist_ok=True)
    except Exception as exc:
        emit("ERROR", "无法创建输出文件夹: %s" % exc)
        return 1

    count = max(1, int(args.count or 1))
    cap, temp_video = open_video_capture(cv2, args.video, args.out)
    if cap is None:
        emit("ERROR", "无法打开视频文件（格式不支持或文件损坏）")
        return 1

    try:
        total = int(cap.get(cv2.CAP_PROP_FRAME_COUNT) or 0)
        fps = float(cap.get(cv2.CAP_PROP_FPS) or 0.0)
        if total <= 0:
            # 某些封装格式拿不到总帧数：顺序读一遍统计总帧数
            counted = 0
            while True:
                ok, _frame = cap.read()
                if not ok:
                    break
                counted += 1
            cap.release()
            total = counted
            if total <= 0:
                emit("ERROR", "无法读取视频帧")
                return 1
            cap = cv2.VideoCapture(temp_video if temp_video else args.video)
            if not cap.isOpened():
                emit("ERROR", "无法重新打开视频文件")
                return 1
        if count > total:
            count = total
        if count == 1:
            indices = [0]
        else:
            indices = [int(round(i * (total - 1) / float(count - 1))) for i in range(count)]
        # 视频很短时采样索引可能重复，去重
        seen = set()
        unique_indices = []
        for idx in indices:
            if idx not in seen:
                seen.add(idx)
                unique_indices.append(idx)
        indices = unique_indices

        base = os.path.splitext(os.path.basename(args.video))[0]
        base = "".join(ch if (ch.isalnum() or ch in "-_") else "_" for ch in base) or "video"
        saved = 0
        total_target = len(indices)
        for order, idx in enumerate(indices):
            cap.set(cv2.CAP_PROP_POS_FRAMES, idx)
            ok, frame = cap.read()
            if (not ok or frame is None) and idx > 0:
                ok, frame = cap.read()
            if not ok or frame is None:
                continue
            out_name = "%s_frame_%06d.jpg" % (base, idx)
            out_path = os.path.join(args.out, out_name)
            # 用 imencode + Python 写文件，保证中文等非 ASCII 输出路径可用
            ok_enc, buf = cv2.imencode(".jpg", frame, [int(cv2.IMWRITE_JPEG_QUALITY), 95])
            if ok_enc:
                try:
                    with open(out_path, "wb") as fp:
                        fp.write(buf.tobytes())
                    saved += 1
                except Exception:
                    pass
            emit("PROGRESS", {"done": order + 1, "total": total_target, "saved": saved})
        if saved <= 0:
            emit("ERROR", "未能从视频中提取到任何画面")
            return 1
        emit("RESULT", {
            "dir": os.path.abspath(args.out),
            "count": saved,
            "totalFrames": total,
            "fps": fps,
        })
        return 0
    finally:
        try:
            cap.release()
        except Exception:
            pass
        if temp_video:
            try:
                os.remove(temp_video)
            except Exception:
                pass


def label_text_of(label_path):
    """读取标注文件内容（去掉首尾空白）；文件不存在或为空返回空字符串"""
    try:
        if not os.path.isfile(label_path):
            return ""
        with open(label_path, "rb") as fp:
            return fp.read().decode("utf-8", errors="replace").strip()
    except Exception:
        return ""


def label_content_hash(label_path):
    text = label_text_of(label_path)
    if not text:
        return ""
    return hashlib.md5(text.encode("utf-8")).hexdigest()


def read_image_file(cv2, np, path):
    """读取图片为 BGR numpy 数组（用 fromfile+imdecode，支持中文等非 ASCII 路径）"""
    try:
        data = np.fromfile(path, dtype=np.uint8)
        if data is None or data.size == 0:
            return None
        return cv2.imdecode(data, cv2.IMREAD_COLOR)
    except Exception:
        return None


def run_autolabel(args):
    """辅助标注：用人工标注图片快速训练轻量辅助模型（或复用缓存模型），批量自动标注未标注图片。

    安全约定（人工标注绝不改动）：
      pending.txt 每行：图片路径 \\t 标注路径 \\t allowReplace(0/1) \\t expectedHash
      - allowReplace=0：未标注图片；推理前 / 写入前若发现已有非空标注（人工刚标注）一律跳过；
      - allowReplace=1：上次辅助标注写入且人工未改动的图片（expectedHash 与当前内容一致才允许刷新纠错），
        人工一旦修改过（hash 不一致）也一律跳过。
    """
    if not args.model or not os.path.isfile(args.model):
        emit("ERROR", "基础模型不存在: %s" % (args.model or ""))
        return 2
    if not args.skip_train and (not args.data or not os.path.isfile(args.data)):
        emit("ERROR", "训练数据配置不存在: %s" % (args.data or ""))
        return 2
    if not args.pending or not os.path.isfile(args.pending):
        emit("ERROR", "未找到待标注图片列表")
        return 2
    project_dir = args.project or os.path.join(os.path.dirname(args.pending), "assist")
    os.makedirs(project_dir, exist_ok=True)
    apply_config_dir(args.config_dir)
    epochs = max(1, int(args.epochs or 10))
    train_imgsz = max(64, int(args.imgsz or 256))
    predict_imgsz = max(64, int(args.predict_imgsz or train_imgsz))
    batch = max(1, int(args.batch or 4))
    predict_batch = max(1, int(args.predict_batch or 8))
    freeze = max(0, int(args.freeze or 0))
    # 小数据集默认 nbs=4：避免 ultralytics 默认 nbs=64 时几乎不更新权重（几轮下来模型完全没学会）
    nbs = max(1, int(args.nbs or 4))
    run_name = args.name or "assist"

    try:
        YOLO = import_yolo(args.repo)
    except Exception as exc:
        emit("ERROR", "无法导入 YOLO 库: %s" % exc)
        return 1

    det_model_path = args.model
    device = pick_device(args.device)
    if not args.skip_train:
        try:
            model = YOLO(args.model)
        except Exception as exc:
            emit("ERROR", "无法加载基础模型: %s" % exc)
            return 1
        emit("PROGRESS", {"stage": "train", "epoch": 0, "total": epochs})
        # 每轮训练结束上报进度（供界面进度条显示）
        try:
            def _on_epoch_end(trainer):
                try:
                    emit("PROGRESS", {"stage": "train",
                                      "epoch": int(getattr(trainer, "epoch", 0)) + 1,
                                      "total": epochs})
                except Exception:
                    pass
            model.add_callback("on_train_epoch_end", _on_epoch_end)
        except Exception:
            pass
        train_kwargs = dict(
            data=args.data,
            epochs=epochs,
            imgsz=train_imgsz,
            batch=batch,
            device=device,
            project=project_dir,
            name=run_name,
            exist_ok=True,
            plots=False,
            verbose=False,
            workers=0,
            cache=True,      # 小数据集缓存在内存，避免每轮重复读盘
            val=False,       # 辅助模型无需每轮验证，显著缩短训练时间
            warmup_epochs=1.0,
            nbs=nbs,
        )
        if freeze > 0:
            train_kwargs["freeze"] = freeze
        try:
            model.train(**train_kwargs)
        except Exception as exc:
            emit("ERROR", "辅助模型训练失败: %s" % exc)
            return 1
        best_path = os.path.join(project_dir, run_name, "weights", "best.pt")
        if not os.path.isfile(best_path):
            best_path = os.path.join(project_dir, run_name, "weights", "last.pt")
        if not os.path.isfile(best_path):
            emit("ERROR", "辅助模型训练完成但未生成权重文件")
            return 1
        det_model_path = best_path

    # 读取待标注列表（图片路径 \t 标注路径 \t 允许刷新 \t 旧辅助标注hash）
    items = []
    try:
        with open(args.pending, "r", encoding="utf-8") as fp:
            for raw in fp:
                line = raw.rstrip("\r\n")
                if not line.strip():
                    continue
                parts = line.split("\t")
                if len(parts) >= 2:
                    allow_replace = len(parts) >= 3 and parts[2].strip() == "1"
                    expected_hash = parts[3].strip() if len(parts) >= 4 else ""
                    items.append((parts[0], parts[1], allow_replace, expected_hash))
    except Exception as exc:
        emit("ERROR", "读取待标注列表失败: %s" % exc)
        return 1

    def may_write_label(label_path, allow_replace, expected_hash):
        """写之前再次确认目标标注仍可写：
        - 未标注图片（allow_replace=0）：仅当标注文件仍不存在 / 为空；
        - 旧辅助标注（allow_replace=1）：仅当内容 hash 仍与上次辅助标注写入时完全一致（人工未改动、未清空）。"""
        current_hash = label_content_hash(label_path)
        if allow_replace:
            return bool(expected_hash) and current_hash == expected_hash
        return not current_hash

    # 过滤掉已不可写的图片（人工标注 / 人工改过或清空的辅助标注）
    usable = []
    for image_path, label_path, allow_replace, expected_hash in items:
        if not os.path.isfile(image_path):
            continue
        if not may_write_label(label_path, allow_replace, expected_hash):
            continue
        usable.append((image_path, label_path, allow_replace, expected_hash))

    total = len(usable)
    if total == 0:
        emit("RESULT", {"images": 0, "boxes": 0, "total": 0, "first": "", "labeled": []})
        return 0

    try:
        import numpy as _np
        import cv2
        det = YOLO(det_model_path)
    except Exception as exc:
        emit("ERROR", "无法加载辅助模型: %s" % exc)
        return 1

    conf = max(0.01, min(0.95, float(args.conf or 0.35)))
    labeled = []
    boxes_total = 0
    emit("PROGRESS", {"stage": "label", "done": 0, "total": total, "first": ""})

    # 批量推理：一次送入多张图片，减少逐张调用的开销；兼容中文路径
    for start in range(0, total, predict_batch):
        chunk = usable[start:start + predict_batch]
        images = []
        valid = []
        for image_path, label_path, allow_replace, expected_hash in chunk:
            if not may_write_label(label_path, allow_replace, expected_hash):
                continue
            img = read_image_file(cv2, _np, image_path)
            if img is None:
                continue
            images.append(img)
            valid.append((image_path, label_path, allow_replace, expected_hash))
        if images:
            results = []
            try:
                results = det.predict(images, imgsz=predict_imgsz, conf=conf, verbose=False,
                                      device=device, save=False)
            except Exception:
                results = []
            for res, (image_path, label_path, allow_replace, expected_hash) in zip(results, valid):
                boxes = getattr(res, "boxes", None)
                if boxes is None or len(boxes) == 0:
                    continue
                shape = getattr(res, "orig_shape", None)
                if not shape or len(shape) < 2:
                    continue
                img_h, img_w = float(shape[0]), float(shape[1])
                if img_h <= 0 or img_w <= 0:
                    continue
                try:
                    xyxy = boxes.xyxy.cpu().numpy() if hasattr(boxes.xyxy, "cpu") else boxes.xyxy
                    clss = boxes.cls.cpu().numpy() if hasattr(boxes.cls, "cpu") else boxes.cls
                    xyxy = _np.asarray(xyxy).reshape(-1, 4)
                    clss = _np.asarray(clss).reshape(-1)
                except Exception:
                    continue
                lines = []
                for b, c in zip(xyxy, clss):
                    x1 = max(0.0, min(float(b[0]), img_w))
                    y1 = max(0.0, min(float(b[1]), img_h))
                    x2 = max(0.0, min(float(b[2]), img_w))
                    y2 = max(0.0, min(float(b[3]), img_h))
                    bw = x2 - x1
                    bh = y2 - y1
                    if bw <= 1.0 or bh <= 1.0:
                        continue
                    cx = (x1 + x2) / 2.0 / img_w
                    cy = (y1 + y2) / 2.0 / img_h
                    nw = bw / img_w
                    nh = bh / img_h
                    lines.append("%d %.6f %.6f %.6f %.6f" % (int(c), cx, cy, nw, nh))
                if not lines:
                    continue
                # 写入前再次确认：人工标注（或人工刚改过的旧辅助标注）绝不覆盖
                if not may_write_label(label_path, allow_replace, expected_hash):
                    continue
                try:
                    out_dir = os.path.dirname(label_path)
                    if out_dir:
                        os.makedirs(out_dir, exist_ok=True)
                    tmp_path = label_path + ".ywa_tmp"
                    with open(tmp_path, "w", encoding="utf-8") as fp:
                        fp.write("\n".join(lines) + "\n")
                    os.replace(tmp_path, label_path)
                except Exception:
                    try:
                        if os.path.isfile(label_path + ".ywa_tmp"):
                            os.remove(label_path + ".ywa_tmp")
                    except Exception:
                        pass
                    continue
                labeled.append(image_path)
                boxes_total += len(lines)
        done = min(total, start + len(chunk))
        emit("PROGRESS", {"stage": "label", "done": done, "total": total,
                          "first": labeled[0] if labeled else ""})

    emit("RESULT", {
        "images": len(labeled),
        "boxes": boxes_total,
        "total": total,
        "first": labeled[0] if labeled else "",
        "labeled": labeled,
    })
    return 0


def extract_imgsz(model):
    """从模型对象中尽量读取训练时的 imgsz（可能是 dict / Namespace / list），读不到返回 0"""
    candidates = []
    model_obj = getattr(model, "model", None)
    if model_obj is not None:
        candidates.append(getattr(model_obj, "args", None))
    ckpt = getattr(model, "ckpt", None)
    if isinstance(ckpt, dict):
        candidates.append(ckpt.get("train_args"))
        candidates.append(ckpt)
    for source in candidates:
        if source is None:
            continue
        if isinstance(source, dict):
            value = source.get("imgsz")
        else:
            value = getattr(source, "imgsz", None)
        if isinstance(value, (list, tuple)):
            values = []
            for item in value:
                try:
                    values.append(int(item))
                except Exception:
                    pass
            if values:
                return max(values)
        elif value:
            try:
                return int(value)
            except Exception:
                pass
    return 0


def run_inspect(args):
    """读取本地 .pt 模型的类别名称列表与建议推理尺寸（导入本地模型时校验并回填配置）"""
    if not args.model or not os.path.isfile(args.model):
        emit("ERROR", "模型文件不存在: %s" % (args.model or ""))
        return 2
    apply_config_dir(args.config_dir)
    try:
        YOLO = import_yolo(args.repo)
        model = YOLO(args.model)
    except Exception as exc:
        emit("ERROR", "模型加载失败: %s" % exc)
        return 1
    names = getattr(model, "names", None)
    classes = []
    if isinstance(names, dict):
        def sort_key(key):
            try:
                return int(key)
            except Exception:
                return 0
        for key in sorted(names.keys(), key=sort_key):
            name = str(names[key]).strip()
            if name and name not in classes:
                classes.append(name)
    elif isinstance(names, (list, tuple)):
        for item in names:
            name = str(item).strip()
            if name and name not in classes:
                classes.append(name)
    imgsz = extract_imgsz(model)
    emit("RESULT", {"classes": classes, "imgsz": imgsz})
    return 0


def run_serve(args):
    if not args.model or not os.path.isfile(args.model):
        emit("ERROR", "模型文件不存在: %s" % (args.model or ""))
        return 2
    apply_config_dir(args.config_dir)
    device = pick_device(args.device)
    try:
        import numpy as np
        import cv2
    except Exception as exc:
        emit("ERROR", "缺少 OpenCV(cv2) 或 numpy: %s" % exc)
        return 1
    try:
        YOLO = import_yolo(args.repo)
        model = YOLO(args.model)
    except Exception as exc:
        emit("ERROR", "模型加载失败: %s" % exc)
        return 1
    emit("READY")

    stdin = sys.stdin.buffer
    while True:
        header = stdin.read(4)
        if not header or len(header) < 4:
            break
        length = int.from_bytes(header, "big")
        if length <= 0 or length > 64 * 1024 * 1024:
            break
        chunks = []
        remaining = length
        while remaining > 0:
            chunk = stdin.read(remaining)
            if not chunk:
                break
            chunks.append(chunk)
            remaining -= len(chunk)
        if remaining > 0:
            break
        try:
            data = b"".join(chunks)
            arr = np.frombuffer(data, dtype=np.uint8)
            img = cv2.imdecode(arr, cv2.IMREAD_COLOR)
            if img is None:
                emit("DET", {"found": False, "error": "画面解码失败"})
                continue
            results = model.predict(img, imgsz=args.imgsz, conf=args.conf, verbose=False, device=device)
            names = getattr(model, "names", None)

            def class_name(cls_idx):
                if isinstance(names, dict):
                    return str(names.get(int(cls_idx), cls_idx))
                if isinstance(names, (list, tuple)) and 0 <= int(cls_idx) < len(names):
                    return str(names[int(cls_idx)])
                return str(cls_idx)

            best_class = -1
            best_conf = 0.0
            best_box = []
            detections = []
            if results:
                boxes = getattr(results[0], "boxes", None)
                if boxes is not None and len(boxes) > 0:
                    confs = boxes.conf.cpu().numpy() if hasattr(boxes.conf, "cpu") else boxes.conf
                    clss = boxes.cls.cpu().numpy() if hasattr(boxes.cls, "cpu") else boxes.cls
                    xyxy = boxes.xyxy.cpu().numpy() if hasattr(boxes.xyxy, "cpu") else boxes.xyxy
                    import numpy as _np
                    confs = _np.asarray(confs).reshape(-1)
                    clss = _np.asarray(clss).reshape(-1)
                    xyxy = _np.asarray(xyxy)
                    for i in range(len(confs)):
                        conf_i = float(confs[i])
                        if conf_i < args.conf:
                            continue
                        cls_i = int(clss[i])
                        box_i = [float(v) for v in xyxy[i].reshape(-1)]
                        detections.append({
                            "class": cls_i,
                            "name": class_name(cls_i),
                            "conf": conf_i,
                            "box": box_i,
                        })
                    if detections:
                        detections.sort(key=lambda d: d["conf"], reverse=True)
                        best = detections[0]
                        best_class = best["class"]
                        best_conf = best["conf"]
                        best_box = best["box"]
            emit("DET", {
                "found": len(detections) > 0,
                "class": best_class,
                "name": class_name(best_class) if best_class >= 0 else "",
                "conf": best_conf,
                "box": best_box,
                "detections": detections,
            })
        except Exception as exc:
            emit("DET", {"found": False, "error": str(exc)})
    return 0


def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["train", "export", "serve", "extract_frames", "autolabel", "inspect"], required=True)
    parser.add_argument("--repo", default="")
    parser.add_argument("--model", default="")
    parser.add_argument("--data", default="")
    parser.add_argument("--project", default="")
    parser.add_argument("--name", default="yolo_train")
    parser.add_argument("--epochs", type=int, default=60)
    parser.add_argument("--imgsz", type=int, default=640)
    parser.add_argument("--batch", type=int, default=8)
    parser.add_argument("--device", default="cpu")
    parser.add_argument("--format", default="onnx")
    parser.add_argument("--output", default="")
    parser.add_argument("--conf", type=float, default=0.25)
    parser.add_argument("--video", default="")
    parser.add_argument("--out", default="")
    parser.add_argument("--count", type=int, default=30)
    parser.add_argument("--pending", default="")
    parser.add_argument("--skip-train", dest="skip_train", action="store_true")
    parser.add_argument("--predict-imgsz", dest="predict_imgsz", type=int, default=0)
    parser.add_argument("--predict-batch", dest="predict_batch", type=int, default=8)
    parser.add_argument("--freeze", type=int, default=0)
    parser.add_argument("--nbs", type=int, default=4)
    parser.add_argument("--config-dir", dest="config_dir", default="")
    args = parser.parse_args()

    if args.mode == "train":
        sys.exit(run_train(args))
    if args.mode == "export":
        sys.exit(run_export(args))
    if args.mode == "serve":
        sys.exit(run_serve(args))
    if args.mode == "extract_frames":
        sys.exit(run_extract_frames(args))
    if args.mode == "autolabel":
        sys.exit(run_autolabel(args))
    if args.mode == "inspect":
        sys.exit(run_inspect(args))
    sys.exit(2)


if __name__ == "__main__":
    main()
