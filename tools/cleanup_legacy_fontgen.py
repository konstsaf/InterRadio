Import("env")

from pathlib import Path


project_dir = Path(env.subst("$PROJECT_DIR"))
legacy_source = project_dir / "src" / "generated" / "noto_oled_fonts.cpp"

if legacy_source.exists():
    legacy_source.unlink()
    generated_dir = legacy_source.parent
    try:
        generated_dir.rmdir()
    except OSError:
        pass
    print("[cleanup] Removed stale Noto OLED font source")
