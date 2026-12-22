"""Publish the current ESP32-S3 application build to the local OTA server."""

import os
import shutil
import sys
from pathlib import Path
from tempfile import NamedTemporaryFile


def publish():
    server_dir = Path(__file__).resolve().parent
    source = server_dir.parents[1] / "firmware_c/build/esp32s3_monitor_c.bin"
    target = server_dir / "firmware/firmware.bin"

    with source.open("rb") as image:
        size = os.fstat(image.fileno()).st_size
        if size == 0:
            raise ValueError(f"Empty firmware image: {source}")

        target.parent.mkdir(exist_ok=True)
        # Stage outside the HTTP document root. Close the file before replacing on Windows.
        with NamedTemporaryFile(dir=server_dir, delete=False) as staged:
            temp_path = Path(staged.name)
        try:
            with temp_path.open("wb") as output:
                shutil.copyfileobj(image, output)
            if temp_path.stat().st_size != size:
                raise OSError("Incomplete firmware copy")
            os.replace(temp_path, target)
        finally:
            temp_path.unlink(missing_ok=True)
    print(f"Published {size} bytes to {target}")


if __name__ == "__main__":
    try:
        publish()
    except (OSError, ValueError) as error:
        sys.exit(f"Publish failed: {error}")
