// array_list_utils.hpp

#ifndef HEP_EVD_PY_ARRAY_UTILS_HPP
#define HEP_EVD_PY_ARRAY_UTILS_HPP

// Standard includes
#include <cstddef>
#include <vector>

// Include nanobind
#include <nanobind/nanobind.h>
namespace nb = nanobind;

namespace HepEVD_py {

// The basic shape information of a ndarray / list.
using BasicSizeInfo = std::vector<int>;

// A 2D table of doubles, stored contiguously in row-major order.
struct DoubleTable {
    size_t rows = 0;
    size_t cols = 0;
    std::vector<double> data;

    const double *row(const size_t i) const { return data.data() + i * cols; }
};

/**
 * Check if the given object is a Python list or tuple.
 *
 * @param obj The object to check
 *
 * @return True if the object is a list or tuple, false otherwise
 */
bool isSequence(nb::handle obj);

/**
 * Check if the given object is an ndarray, a list or a tuple.
 *
 * @param obj The object to check
 *
 * @return True if the object is an ndarray, list or tuple, false otherwise
 */
bool isArrayOrList(nb::handle obj);

/**
 * Read a 1D list / tuple / array (any dtype) as a vector of doubles.
 *
 * @param obj The handle object to convert
 *
 * @return The values
 *
 * @throws std::runtime_error if the input is not 1D
 */
std::vector<double> getColumn(nb::handle obj);

/**
 * Retrieves items from the given object based on index and size.
 *
 * For an ndarray, the array is treated as flat (in row-major order), and
 * `size` items are read starting at `index * size`. For a list, if the
 * element at `index` is itself a list / array, the items are read from it,
 * otherwise the first `size` items of the list are read.
 *
 * @param obj The object to extract items from
 * @param index The starting index for extraction
 * @param size The number of items to extract
 *
 * @return A vector containing the extracted items
 *
 * @throws std::runtime_error if the input type is unknown, or too small
 */
std::vector<double> getItems(nb::handle obj, int index, int size);

/**
 * Convert a 2D list / array (any dtype, memory layout or mix of lists and
 * arrays) into a contiguous table of doubles.
 *
 * @param obj The handle object to convert
 *
 * @return The table. An empty list gives an empty table.
 *
 * @throws std::runtime_error if the input is not 2D, or rows differ in length
 */
DoubleTable getTable(nb::handle obj);

/**
 * Retrieves the basic size information from the input handle object.
 *
 * For lists, only the first element is inspected for nested sizes.
 *
 * @param obj The handle object to extract size information from
 *
 * @return A vector containing the basic size information
 *
 * @throws std::runtime_error if the input type is unknown
 */
BasicSizeInfo getBasicSizeInfo(nb::handle obj);

} // namespace HepEVD_py

#endif // HEP_EVD_PY_ARRAY_UTILS_HPP
