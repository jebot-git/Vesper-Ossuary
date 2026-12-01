#!/usr/bin/env python3
"""Fetch, verify, and extract the 22 OpenGameArt CC0 enemy sources into a local cache."""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import html
import json
import re
import shutil
import subprocess
import tarfile
import tempfile
import time
import zipfile
from pathlib import Path
from urllib.parse import unquote, urljoin, urlparse
from urllib.request import Request, urlopen

USER_AGENT = "Vesper-Ossuary-CC0-Enemy-Scout/1.0 (+https://opengameart.org)"
DEFAULT_CACHE = Path("/tmp/vesper_cc0_enemies_cache")
SOURCES_PATH = Path(__file__).with_name("sources.json")

OGA_URLS = [
    "https://opengameart.org/content/the-angler-man",
    "https://opengameart.org/content/creature-design-1",
    "https://opengameart.org/content/m455-kiru-bot",
    "https://opengameart.org/content/creature-with-blade-arms",
    "https://opengameart.org/content/ssag-beetle-eye",
    "https://opengameart.org/content/jaws-sketch",
    "https://opengameart.org/content/orc-that-hunts-humans",
    "https://opengameart.org/content/creature-painting-spine",
    "https://opengameart.org/content/creature-with-many-heads",
    "https://opengameart.org/content/big-tusked-brut",
    "https://opengameart.org/content/creature-silhouettes",
    "https://opengameart.org/content/mutant-cook",
    "https://opengameart.org/content/venomous-giant-worm-enemy",
    "https://opengameart.org/content/textured-red-creature-views",
    "https://opengameart.org/content/flaming-creature-design-with-morphing-hand",
    "https://opengameart.org/content/pixelated-malformed-zombie-0",
    "https://opengameart.org/content/toad-monster",
    "https://opengameart.org/content/husk-mutant",
    "https://opengameart.org/content/monster-mutant-for-fps-game",
    "https://opengameart.org/content/3d-horror-game-monster",
    "https://opengameart.org/content/glutton-demon",
    "https://opengameart.org/content/3d-angler-man",
]


def http_get_text(url: str, timeout: int = 60) -> str:
    req = Request(url, headers={"User-Agent": USER_AGENT})
    with urlopen(req, timeout=timeout) as resp:
        return resp.read().decode("utf-8", errors="replace")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def download_file(url: str, dest: Path, expected_sha256: str | None = None) -> tuple[str, int]:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_file():
        digest = sha256_file(dest)
        if expected_sha256 is None or digest == expected_sha256:
            return digest, dest.stat().st_size

    last_err: Exception | None = None
    for attempt in range(3):
        with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as tmp:
            tmp_path = Path(tmp.name)
        try:
            req = Request(url, headers={"User-Agent": USER_AGENT})
            with urlopen(req, timeout=300) as resp, tmp_path.open("wb") as out:
                shutil.copyfileobj(resp, out, length=1 << 16)
            digest = sha256_file(tmp_path)
            if expected_sha256 is not None and digest != expected_sha256:
                raise ValueError(f"SHA-256 mismatch for {dest.name}: got {digest}, expected {expected_sha256}")
            tmp_path.replace(dest)
            return digest, dest.stat().st_size
        except Exception as exc:
            last_err = exc
            tmp_path.unlink(missing_ok=True)
            if attempt < 2:
                time.sleep(1.5 * (attempt + 1))
        finally:
            tmp_path.unlink(missing_ok=True)
    raise RuntimeError(f"Failed downloading {url}: {last_err}")


def extract_archive(archive_path: Path, extract_root: Path) -> list[str]:
    extracted: list[str] = []
    suffix = archive_path.suffix.lower()
    name_lower = archive_path.name.lower()

    if zipfile.is_zipfile(archive_path):
        dest_dir = (extract_root / archive_path.stem).resolve()
        dest_dir.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(archive_path) as zf:
            for member in zf.infolist():
                if member.is_dir():
                    continue
                rel = member.filename.replace("\\", "/").lstrip("/")
                target = (dest_dir / rel).resolve()
                if not target.is_relative_to(dest_dir):
                    raise ValueError(f"Unsafe zip path: {member.filename}")
                target.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(member) as src, target.open("wb") as dst:
                    shutil.copyfileobj(src, dst)
                extracted.append(str(target.relative_to(extract_root)))
        return sorted(extracted)

    if tarfile.is_tarfile(archive_path) and any(
        name_lower.endswith(ext) for ext in (".tar", ".tar.gz", ".tgz", ".tar.bz2", ".tar.xz")
    ):
        dest_dir = (extract_root / archive_path.stem).resolve()
        dest_dir.mkdir(parents=True, exist_ok=True)
        with tarfile.open(archive_path) as tf:
            for member in tf.getmembers():
                if not member.isfile():
                    continue
                rel = member.name.replace("\\", "/").lstrip("/")
                target = (dest_dir / rel).resolve()
                if not target.is_relative_to(dest_dir):
                    raise ValueError(f"Unsafe tar path: {member.name}")
                target.parent.mkdir(parents=True, exist_ok=True)
                fobj = tf.extractfile(member)
                if fobj is not None:
                    with fobj, target.open("wb") as dst:
                        shutil.copyfileobj(fobj, dst)
                    extracted.append(str(target.relative_to(extract_root)))
        return sorted(extracted)

    if suffix in (".7z", ".rar"):
        dest_dir = (extract_root / archive_path.stem).resolve()
        dest_dir.mkdir(parents=True, exist_ok=True)
        tool = shutil.which("7z") or shutil.which("7za") or (shutil.which("unrar") if suffix == ".rar" else None)
        if tool:
            cmd = [tool, "x", "-y", f"-o{dest_dir}", str(archive_path)]
            if Path(tool).name == "unrar":
                cmd = [tool, "x", "-y", str(archive_path), str(dest_dir) + "/"]
            subprocess.run(cmd, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            for p in sorted(dest_dir.rglob("*")):
                if p.is_file():
                    extracted.append(str(p.relative_to(extract_root)))
        return extracted

    return extracted


def parse_oga_page(url: str, page_html: str) -> dict:
    slug = url.rstrip("/").split("/")[-1]

    # Title from og:title or <h2> inside field-name-title or <title>
    title = slug
    m = re.search(r'<meta\s+property="og:title"\s+content="([^"]+)"', page_html)
    if not m:
        m = re.search(r"<h2[^>]*>([^<]+)</h2>", page_html)
    if not m:
        m = re.search(r"<title>([^<]+)</title>", page_html)
    if m:
        title = html.unescape(m.group(1)).replace(" | OpenGameArt.org", "").strip()

    # Author from username link
    author = "unknown"
    m = re.search(r'class="username"[^>]*>([^<]+)</a>', page_html)
    if m:
        author = html.unescape(m.group(1)).strip()

    # Art type (2D Art / 3D Art / etc.)
    art_type = "unknown"
    m = re.search(r'field-name-field-art-type.*?<a[^>]*>([^<]+)</a>', page_html, re.S)
    if m:
        art_type = html.unescape(m.group(1)).strip()

    # CC0 confirmation
    cc0_confirmed = bool(
        re.search(r"creativecommons\.org/publicdomain/zero/1\.0", page_html, re.I)
        or re.search(r">CC0<", page_html)
    )
    license_str = "CC0 1.0" if cc0_confirmed else "UNCONFIRMED"

    # File attachments: look inside field-name-field-art-files first
    file_urls: list[str] = []
    seen: set[str] = set()
    files_block = re.search(r'field-name-field-art-files(.*?)(?:field-name-|</div>\s*</div>\s*</div>)', page_html, re.S)
    search_html = files_block.group(1) if files_block else page_html

    for href in re.findall(r'href="(https?://opengameart\.org/sites/default/files/[^"]+)"', search_html):
        # Skip thumbnail styles
        if "/styles/" in href:
            continue
        clean = html.unescape(href)
        if clean not in seen:
            seen.add(clean)
            file_urls.append(clean)

    # Also check relative /sites/default/files/... links inside files block
    for href in re.findall(r'href="(/sites/default/files/[^"]+)"', search_html):
        if "/styles/" in href:
            continue
        clean = urljoin("https://opengameart.org", html.unescape(href))
        if clean not in seen:
            seen.add(clean)
            file_urls.append(clean)

    # Fallback: if no files found in field-art-files, look at full page non-style file links
    if not file_urls:
        for href in re.findall(r'href="(https?://opengameart\.org/sites/default/files/[^"]+)"', page_html):
            if "/styles/" in href or "/pictures/" in href or "/icon" in href:
                continue
            clean = html.unescape(href)
            if clean not in seen:
                seen.add(clean)
                file_urls.append(clean)

    return {
        "slug": slug,
        "title": title,
        "author": author,
        "art_type": art_type,
        "page": url,
        "license": license_str,
        "license_url": "https://creativecommons.org/publicdomain/zero/1.0/" if cc0_confirmed else "",
        "cc0_confirmed": cc0_confirmed,
        "file_urls": file_urls,
    }


def _fetch_one(idx: int, url: str, cache: Path) -> tuple[int, dict]:
    print(f"[{idx:02d}/{len(OGA_URLS)}] Fetching page: {url}", flush=True)
    page_html = http_get_text(url)
    meta = parse_oga_page(url, page_html)
    if not meta["cc0_confirmed"]:
        raise RuntimeError(f"CC0 license not confirmed on {url}")

    slug_dir = cache / meta["slug"]
    slug_dir.mkdir(parents=True, exist_ok=True)
    extract_root = slug_dir / "extracted"

    downloads = []
    for furl in meta.pop("file_urls"):
        fname = unquote(Path(urlparse(furl).path).name)
        dest = slug_dir / fname
        digest, size = download_file(furl, dest)
        extracted = extract_archive(dest, extract_root)
        entry = {
            "name": fname,
            "url": furl,
            "sha256": digest,
            "bytes": size,
        }
        if extracted:
            entry["extracted_files"] = extracted
        downloads.append(entry)
        print(
            f"  [{idx:02d}] {meta['slug']}/{fname} ({size:,} B, sha256={digest[:12]}...)"
            + (f" [extracted {len(extracted)} files]" if extracted else ""),
            flush=True,
        )

    meta["downloads"] = downloads
    return idx, meta


def discover_and_fetch(cache: Path, workers: int = 8) -> dict:
    cache.mkdir(parents=True, exist_ok=True)
    indexed: dict[int, dict] = {}
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = [pool.submit(_fetch_one, idx, url, cache) for idx, url in enumerate(OGA_URLS, 1)]
        for fut in as_completed(futures):
            idx, meta = fut.result()
            indexed[idx] = meta
    records = [indexed[i] for i in range(1, len(OGA_URLS) + 1)]

    payload = {
        "cache_dir": str(cache),
        "source_count": len(records),
        "sources": records,
    }
    SOURCES_PATH.write_text(json.dumps(payload, indent=2) + "\n")
    print(f"Wrote {SOURCES_PATH} ({len(records)} sources).", flush=True)
    return payload


def populate_from_manifest(cache: Path) -> None:
    data = json.loads(SOURCES_PATH.read_text())
    cache.mkdir(parents=True, exist_ok=True)
    for src in data["sources"]:
        slug_dir = cache / src["slug"]
        extract_root = slug_dir / "extracted"
        for dl in src["downloads"]:
            dest = slug_dir / dl["name"]
            download_file(dl["url"], dest, expected_sha256=dl["sha256"])
            extract_archive(dest, extract_root)
    print(f"Verified/populated {len(data['sources'])} sources into {cache}.", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=DEFAULT_CACHE, help="Cache directory for raw downloads")
    parser.add_argument("--refresh", action="store_true", help="Re-scrape all 22 OpenGameArt pages and rebuild sources.json")
    args = parser.parse_args()

    if args.refresh or not SOURCES_PATH.is_file():
        discover_and_fetch(args.cache)
    else:
        populate_from_manifest(args.cache)


if __name__ == "__main__":
    main()
