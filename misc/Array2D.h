#pragma once
#include <memory>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <pstl/glue_execution_defs.h>


template <typename T>
class Array2D {

private:
    std::vector< std::vector<T> > data;
public:

    int width{}, height{};

    Array2D() = default;

    explicit Array2D(const int size):
    data(size, std::vector<T>(size)),
    width(size),
    height(size) {};

    Array2D(const int h ,const int w):
    data(h, std::vector<T>(w)),
    width(w),
    height(h) {};

    [[nodiscard]] T get(const int h, const int w) {
        return data[h][w];
    }
    [[nodiscard]] std::vector<T> get(const int h) {
        return data[h];
    }

    void set(const int h, const int w, const T val) {
        data[h][w] = val;
    }

    void print(const std::string &delimiter = ", ", const std::string &lineDelimiter = "\n") const {
        for (auto line : data) {
            for ( auto cell : line) {
                std::cout << cell << delimiter;
            }
            std::cout << lineDelimiter;
        }
    }


    Array2D& operator+=(const Array2D& other) {
        if (width != other.width || height != other.height)
            throw std::invalid_argument("size mismatch");
        for (int x = 0; x < width; ++x)
            for (int y = 0; y < height; ++y)
                data[x][y] += other.data[x][y];
        return *this;
    }
    Array2D& operator-=(const Array2D& other) {
        if (width != other.width || height != other.height)
            throw std::invalid_argument("size mismatch");
        for (int x = 0; x < width; ++x)
            for (int y = 0; y < height; ++y)
                data[x][y] -= other.data[x][y];
        return *this;
    }

    Array2D& operator =(const Array2D<T> &other) {
        data.clear();
        data = other.data;
        width = other.width;
        height = other.height;
        return *this;
    };

    Array2D& operator =( std::vector< std::vector<T> > other) {
        data = other;
        return *this;
    }
    std::vector<T>& operator[](const int x){
        return data[x];
    }

    void wipe(T value = -1) {
        for (int i = 0; i < height; i++) {
            for (int j = 0; j < width; ++j) {
                data[i][j] = value;
            }
        }
    }

    [[nodiscard]] std::pair<T*,int> to_1D_array() {
        long size = height*width;
        T* arr = new T[size];

        return {arr, size};
    }

    void import_from_1D_array(T* arr, const long size) {
        if (size/height != width) {
            std::cerr << "Importing from array: size don't match internal dimensions" << std::endl;
            throw std::runtime_error("Dimensions missmatch");
        }else {
            for (int i = 0; i < height; ++i) {
                for (int j = 0; j < width; ++j) {
                    data[i][j] = arr[width*i+j];
                }
            }
        }
    }

    auto begin() { return data.begin(); };
    auto end() {return data.end(); }
};
    template <typename TYPE>
    static void printArray(TYPE* arr, const long cells, long items_per_line = -1, const char* delimiter = ", ") {
        items_per_line = (items_per_line == -1) ? cells : items_per_line;
        for (int i = 0; i < cells; ++i) {
            if ( i % items_per_line == 0 ) {
                std::cout << std::endl;
            }
            auto num = arr[i];
            std::cout << num << delimiter;
        }
        std::cout << std::endl;
        std::cout.flush();
    }
