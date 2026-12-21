//
// Array / List Utility Functions
//
// Abstract away some of the common array/list operations,
// such that it doesn't matter if the input is an ndarray or
// Python list.

// Local Includes
#include "include/array_list_utils.hpp"

// Standard includes
#include <stdexcept>
#include <string>

// Include nanobind
#include <nanobind/nanobind.h>
#include <nanobind/ndarray.h>

namespace nb = nanobind;

namespace HepEVD_py {

// A C-contiguous, CPU, double precision array.
//
// Casting to this (with conversion enabled, the default for nb::cast) makes
// nanobind convert other dtypes, and copy strided / Fortran-ordered arrays,
// so the data can always be read as a flat row-major buffer.
template <typename... Args> using DoubleArray = nb::ndarray<const double, nb::c_contig, nb::device::cpu, Args...>;

bool isSequence(nb::handle obj) { return nb::isinstance<nb::list>(obj) || nb::isinstance<nb::tuple>(obj); }

bool isArrayOrList(nb::handle obj) { return isSequence(obj) || nb::isinstance<nb::ndarray<nb::ro>>(obj); }

nb::list asList(nb::handle obj) {
    if (nb::isinstance<nb::list>(obj))
        return nb::borrow<nb::list>(obj);
    return nb::steal<nb::list>(PySequence_List(obj.ptr()));
}

std::vector<double> getItems(nb::handle obj, int index, int size) {

    if (!isArrayOrList(obj))
        throw std::runtime_error("HepEVD: Object must be an array or list");

    if (nb::isinstance<nb::ndarray<nb::ro>>(obj)) {
        const auto array = nb::cast<DoubleArray<>>(obj);
        const size_t offset = static_cast<size_t>(index) * size;

        if (offset + size > array.size())
            throw std::runtime_error("HepEVD: Array has too few elements, expected at least " +
                                     std::to_string(offset + size));

        const double *data = array.data();
        return std::vector<double>(data + offset, data + offset + size);
    }

    nb::list list = asList(obj);

    if (index >= 0 && static_cast<size_t>(index) < list.size() && isArrayOrList(list[index]))
        return getItems(list[index], 0, size);

    if (list.size() < static_cast<size_t>(size))
        throw std::runtime_error("HepEVD: List has " + std::to_string(list.size()) + " elements, expected " +
                                 std::to_string(size));

    std::vector<double> items;
    items.reserve(size);

    for (int i = 0; i < size; i++)
        items.push_back(nb::cast<double>(list[i]));

    return items;
}

DoubleTable getTable(nb::handle obj) {

    DoubleTable table;

    if (nb::isinstance<nb::ndarray<nb::ro>>(obj)) {
        // An empty array, such as np.array([]), has no columns, so is an empty table.
        if (nb::cast<nb::ndarray<nb::ro>>(obj).size() == 0)
            return table;

        const auto array = nb::cast<DoubleArray<nb::ndim<2>>>(obj);
        table.rows = array.shape(0);
        table.cols = array.shape(1);
        table.data.assign(array.data(), array.data() + array.size());
        return table;
    }

    if (!isSequence(obj))
        throw std::runtime_error("HepEVD: Input must be a 2D array or list");

    nb::list list = asList(obj);
    table.rows = list.size();

    if (table.rows == 0)
        return table;

    for (size_t i = 0; i < table.rows; i++) {
        nb::handle row = list[i];

        if (!isArrayOrList(row))
            throw std::runtime_error("HepEVD: Input must be 2D, but row " + std::to_string(i) +
                                     " is not a list or array");

        const BasicSizeInfo rowSize = getBasicSizeInfo(row);

        if (rowSize.size() != 1)
            throw std::runtime_error("HepEVD: Input must be 2D, but row " + std::to_string(i) + " is not 1D");

        if (i == 0) {
            table.cols = rowSize[0];
            table.data.reserve(table.rows * table.cols);
        } else if (static_cast<size_t>(rowSize[0]) != table.cols) {
            throw std::runtime_error("HepEVD: All rows must be the same length, but row " + std::to_string(i) +
                                     " has " + std::to_string(rowSize[0]) + " columns, not " +
                                     std::to_string(table.cols));
        }

        const std::vector<double> items = getItems(row, 0, table.cols);
        table.data.insert(table.data.end(), items.begin(), items.end());
    }

    return table;
}

std::vector<double> getColumn(nb::handle obj) {

    if (nb::isinstance<nb::ndarray<nb::ro>>(obj)) {
        const auto array = nb::cast<DoubleArray<>>(obj);

        if (array.ndim() != 1)
            throw std::runtime_error("HepEVD: Expected a 1D array, not " + std::to_string(array.ndim()) + "D");

        return std::vector<double>(array.data(), array.data() + array.size());
    }

    if (!isSequence(obj))
        throw std::runtime_error("HepEVD: Expected a 1D list or array");

    nb::list list = asList(obj);
    std::vector<double> items;
    items.reserve(list.size());

    for (size_t i = 0; i < list.size(); i++)
        items.push_back(nb::cast<double>(list[i]));

    return items;
}

BasicSizeInfo getBasicSizeInfo(nb::handle obj) {

    if (isSequence(obj)) {
        nb::list list = asList(obj);
        BasicSizeInfo size({static_cast<int>(list.size())});

        if (list.size() == 0)
            return size;

        nb::object child = nb::object(list[0]);

        if (isArrayOrList(child)) {
            try {
                BasicSizeInfo childSize = getBasicSizeInfo(child);
                size.insert(size.end(), childSize.begin(), childSize.end());
            } catch (...) {
            }
        }

        return size;
    } else if (nb::isinstance<nb::ndarray<nb::ro>>(obj)) {
        nb::ndarray<nb::ro> array = nb::cast<nb::ndarray<nb::ro>>(obj);
        return BasicSizeInfo(array.shape_ptr(), array.shape_ptr() + array.ndim());
    }

    throw std::runtime_error("HepEVD: Unknown input type!");
}

} // namespace HepEVD_py
