"""Zero-leak HTTP upload/download CLI helper for Tripo Studio grants and CloudFront assets.
Exports: upload_file, download_file, main
"""
from __future__ import annotations

import argparse
import hashlib
import json
import mimetypes
import os
import sys
import urllib.request
from typing import Any

_DEFAULT_UA = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"


def _resolve_url(args: argparse.Namespace) -> str:
    if args.url:
        return args.url.strip()
    if args.url_env:
        val = os.environ.get(args.url_env, "").strip()
        if not val:
            raise ValueError(f"Environment variable {args.url_env!r} is empty or unset")
        return val
    if args.url_stdin:
        val = sys.stdin.read().strip()
        if not val:
            raise ValueError("No URL received on stdin")
        return val
    raise ValueError("Specify one of --url, --url-env, or --url-stdin")


def _resolve_headers(args: argparse.Namespace) -> dict[str, str]:
    raw: str | None = None
    if getattr(args, "headers_json", None):
        spec = args.headers_json.strip()
        if spec.startswith("@"):
            with open(os.path.abspath(spec[1:]), "r", encoding="utf-8") as f:
                raw = f.read().strip()
        else:
            raw = spec
    elif getattr(args, "headers_env", None):
        raw = os.environ.get(args.headers_env, "").strip()
        if not raw:
            raise ValueError(f"Environment variable {args.headers_env!r} is empty or unset")
    if not raw:
        return {}
    parsed = json.loads(raw)
    if not isinstance(parsed, dict):
        raise ValueError("Headers JSON must be an object mapping header names to strings")
    return {str(k): str(v) for k, v in parsed.items()}


def upload_file(
    file_path: str,
    put_url: str,
    *,
    content_type: str | None = None,
    headers: dict[str, str] | None = None,
    timeout: int = 180,
) -> dict[str, Any]:
    """Upload a local file via HTTP PUT to a presigned grant URL without logging the URL or header values."""
    abs_path = os.path.abspath(file_path)
    if not os.path.isfile(abs_path):
        raise FileNotFoundError(f"Upload file not found: {abs_path}")
    with open(abs_path, "rb") as f:
        data = f.read()
    extra = {str(k): str(v) for k, v in (headers or {}).items()}
    extra_lower = {k.lower(): v for k, v in extra.items()}
    ctype = content_type or extra_lower.get("content-type") or mimetypes.guess_type(abs_path)[0] or "application/octet-stream"
    req = urllib.request.Request(put_url, data=data, method="PUT")
    req.add_header("Content-Type", ctype)
    req.add_header("Content-Length", str(len(data)))
    req.add_header("User-Agent", _DEFAULT_UA)
    applied_keys: list[str] = []
    for k, v in extra.items():
        lk = k.lower()
        if lk in ("content-type", "content-length", "user-agent"):
            continue
        req.add_header(k, v)
        applied_keys.append(k)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        status = int(getattr(resp, "status", 200))
    return {
        "ok": 200 <= status < 300,
        "action": "upload",
        "file": abs_path,
        "content_type": ctype,
        "bytes": len(data),
        "status": status,
        "extra_header_keys": sorted(applied_keys),
    }


def download_file(asset_url: str, out_path: str, *, timeout: int = 300) -> dict[str, Any]:
    """Download a Tripo/CloudFront asset with Mozilla User-Agent and atomic `.part` write (zero URL leaks)."""
    abs_out = os.path.abspath(out_path)
    os.makedirs(os.path.dirname(abs_out), exist_ok=True)
    tmp_part = abs_out + ".part"

    req = urllib.request.Request(asset_url, method="GET")
    req.add_header("User-Agent", _DEFAULT_UA)
    h = hashlib.sha256()
    total = 0
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            status = int(getattr(resp, "status", 200))
            with open(tmp_part, "wb") as out_f:
                while True:
                    chunk = resp.read(262144)
                    if not chunk:
                        break
                    out_f.write(chunk)
                    h.update(chunk)
                    total += len(chunk)
        os.replace(tmp_part, abs_out)
    except Exception:
        if os.path.exists(tmp_part):
            try:
                os.remove(tmp_part)
            except OSError:
                pass
        raise

    return {
        "ok": (200 <= status < 300) and total > 0,
        "action": "download",
        "out": abs_out,
        "bytes": total,
        "status": status,
        "sha256": h.hexdigest(),
    }


def _build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Zero-leak Tripo HTTP PUT/GET transfer helper")
    sub = p.add_subparsers(dest="cmd", required=True)

    for name in ("upload", "download"):
        sp = sub.add_parser(name)
        sp.add_argument("--url", default=None)
        sp.add_argument("--url-env", default=None)
        sp.add_argument("--url-stdin", action="store_true")
        sp.add_argument("--timeout", type=int, default=240)
        if name == "upload":
            sp.add_argument("--file", required=True)
            sp.add_argument("--content-type", default=None)
            sp.add_argument("--headers-json", default=None, help="JSON object (or @path.json) of required PUT headers")
            sp.add_argument("--headers-env", default=None, help="Env var containing JSON object of required PUT headers")
        else:
            sp.add_argument("--out", required=True)
    return p


def main() -> int:
    args = _build_parser().parse_args()
    url = _resolve_url(args)
    if args.cmd == "upload":
        headers = _resolve_headers(args)
        res = upload_file(args.file, url, content_type=args.content_type, headers=headers, timeout=args.timeout)
    else:
        res = download_file(url, args.out, timeout=args.timeout)
    print("PIPELINE_RESULT:" + json.dumps(res, ensure_ascii=False))
    return 0 if res.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(main())
