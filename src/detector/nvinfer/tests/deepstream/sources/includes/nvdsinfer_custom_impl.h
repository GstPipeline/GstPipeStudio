// nvdsinfer_custom_impl.h – stands in for DeepStream's header of this name in
// a test: only the names that the C++ written by detector.nvinfer uses.
// SPDX-License-Identifier: MIT
#ifndef GPS_DETECTOR_NVINFER_TESTS_DEEPSTREAM_SOURCES_INCLUDES_NVDSINFER_CUSTOM_IMPL_H_
#define GPS_DETECTOR_NVINFER_TESTS_DEEPSTREAM_SOURCES_INCLUDES_NVDSINFER_CUSTOM_IMPL_H_

#include <string>
#include <vector>

// NOLINTBEGIN(readability-identifier-naming): the names are DeepStream's
enum NvDsInferDataType { FLOAT = 0, INT32 = 3 };
struct NvDsInferDims {
  unsigned numDims = 0, d[8] = {}, numElements = 0;
};
struct NvDsInferLayerInfo {
  NvDsInferDataType dataType = FLOAT;
  NvDsInferDims inferDims;
  const char* layerName = nullptr;
  void* buffer = nullptr;
};
struct NvDsInferNetworkInfo {
  unsigned width = 0, height = 0, channels = 3;
};
struct NvDsInferParseDetectionParams {
  std::vector<float> perClassPreclusterThreshold;
};
struct NvDsInferObjectDetectionInfo {
  unsigned classId = 0;
  float left = 0, top = 0, width = 0, height = 0, detectionConfidence = 0;
};
#define CHECK_CUSTOM_PARSE_FUNC_PROTOTYPE(function) \
  static_assert(__is_same(decltype(&function), GpsParse), "not a parser")
using GpsParse = bool (*)(const std::vector<NvDsInferLayerInfo>&,
                          const NvDsInferNetworkInfo&,
                          const NvDsInferParseDetectionParams&,
                          std::vector<NvDsInferObjectDetectionInfo>&);
// NOLINTEND(readability-identifier-naming)

#endif  // GPS_DETECTOR_NVINFER_TESTS_DEEPSTREAM_SOURCES_INCLUDES_NVDSINFER_CUSTOM_IMPL_H_
