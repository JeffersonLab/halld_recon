# FindTensorFlowLite
# ------------------
# Locate the TensorFlow Lite C++ library (libtflite) and its headers.
#
# The GlueX environment points at a TensorFlow source tree with a built lib/ using
# TENSORFLOW_LITE: the headers are included as <tensorflow/lite/...> from the tree root.
# TensorFlowLite_ROOT works as for any CMake package.
#
# Resulting target:
#  TensorFlowLite::tflite — libtflite with its include directory

find_path(TensorFlowLite_INCLUDE_DIR
  NAMES tensorflow/lite/interpreter.h
  HINTS ENV TENSORFLOW_LITE)

find_library(TensorFlowLite_LIBRARY
  NAMES tflite
  HINTS ENV TENSORFLOW_LITE
  PATH_SUFFIXES lib)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(TensorFlowLite
  REQUIRED_VARS TensorFlowLite_INCLUDE_DIR TensorFlowLite_LIBRARY)

if(TensorFlowLite_FOUND AND NOT TARGET TensorFlowLite::tflite)
  add_library(TensorFlowLite::tflite UNKNOWN IMPORTED)
  set_target_properties(TensorFlowLite::tflite PROPERTIES
    IMPORTED_LOCATION "${TensorFlowLite_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${TensorFlowLite_INCLUDE_DIR}")
endif()

mark_as_advanced(TensorFlowLite_INCLUDE_DIR TensorFlowLite_LIBRARY)
