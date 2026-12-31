"""Turn a portrait into an anime picture with a local ONNX model.

Usage: python anime_test.py MODEL.onnx PHOTO.jpg OUTPUT.png

Nothing is sent over the network.
"""

import sys
import time

import numpy as np
import onnxruntime as ort
from PIL import Image, ImageOps

SIZE = 512


def prepare(path):
    """Photo -> array of shape (1, 3, SIZE, SIZE) with values from -1 to 1."""
    image = ImageOps.exif_transpose(Image.open(path)).convert("RGB")
    # Crops the middle square, then resizes it
    image = ImageOps.fit(image, (SIZE, SIZE), Image.Resampling.LANCZOS)
    pixels = np.asarray(image, dtype=np.float32) / 127.5 - 1.0  # height, width, colour
    return pixels.transpose(2, 0, 1)[np.newaxis]


def to_image(output):
    """The model's (1, 3, height, width) output -> picture."""
    pixels = (np.clip(output[0], -1.0, 1.0) + 1.0) * 127.5
    return Image.fromarray(pixels.transpose(1, 2, 0).round().astype(np.uint8))


def main(argv):
    if len(argv) != 4:
        print(__doc__)
        return 2
    model_path, photo_path, output_path = argv[1:]

    session = ort.InferenceSession(model_path, providers=["CPUExecutionProvider"])
    model_input = session.get_inputs()[0]
    model_output = session.get_outputs()[0]
    print(f"input : {model_input.name} {model_input.shape} {model_input.type}")
    print(f"output: {model_output.name} {model_output.shape} {model_output.type}")

    data = prepare(photo_path)
    start = time.perf_counter()
    result = session.run([model_output.name], {model_input.name: data})[0]
    print(f"converted in {time.perf_counter() - start:.1f} s")

    to_image(result).save(output_path)
    print(f"saved {output_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
