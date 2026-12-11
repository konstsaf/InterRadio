Import("env")

import subprocess
from pathlib import Path

project_dir = Path(env.subst("$PROJECT_DIR"))
generator = project_dir / "tools" / "generate_oled_fonts.py"
command = ["/usr/bin/python3", str(generator)]

result = subprocess.run(command, cwd=str(project_dir))
if result.returncode != 0:
    raise RuntimeError(
        "Noto OLED font generation failed. Install dependencies with: "
        "sudo apt install fonts-noto-core fontconfig python3-pil"
    )
