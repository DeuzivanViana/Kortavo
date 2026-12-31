#!/usr/bin/env python3
"""Makes app/src/main/cpp/models/person.bin of the model of Robust Video Matting (GPL-3.0, github.com/PeterL1n/RobustVideoMatting):

    pip install onnx numpy
    curl -LO https://github.com/PeterL1n/RobustVideoMatting/releases/download/v1.0.0/rvm_mobilenetv3_fp32.onnx
    tools/pack_person_model.py rvm_mobilenetv3_fp32.onnx app/src/main/cpp/models/person.bin

The file holds the numbers of each convolution in the order in which src/vision/person_net.cpp takes them: for each output
one float to multiply by, then its weights as whole numbers from -127 to 127, a byte each, then the biases as floats. The
last part of the model, which makes a small matte fit a large picture, is left out: the shader does that.
"""
import sys

import numpy
import onnx
from onnx import numpy_helper

LAST = "752"  # what comes before the refiner

graph = onnx.load(sys.argv[1]).graph
numbers = {tensor.name: numpy_helper.to_array(tensor).astype(numpy.float32) for tensor in graph.initializer}
with open(sys.argv[2], "wb") as file:
    file.write(b"KPM1")
    for node in graph.node:
        if node.op_type != "Conv":
            continue
        weights = numbers[node.input[1]]
        rows = weights.reshape(weights.shape[0], -1)
        scales = numpy.maximum(numpy.abs(rows).max(axis=1), 1e-12) / 127
        file.write(scales.astype("<f4").tobytes())
        file.write(numpy.rint(rows / scales[:, None]).astype(numpy.int8).tobytes())
        if len(node.input) > 2:
            file.write(numbers[node.input[2]].astype("<f4").tobytes())
        if node.output[0] == LAST:
            break
    else:
        sys.exit("This is another model")
