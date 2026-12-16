// SafeTensors: a small reader of the safetensors weight format (https://huggingface.co/docs/safetensors).
//
// The file is: an 8-byte little-endian header length L, a JSON header of L bytes, then the raw tensor data. The header
// is one object: per tensor {"dtype": "F32", "shape": [...], "data_offsets": [begin, end]} (offsets in bytes from the
// end of the header), and an optional "__metadata__" object of string values. This reader parses exactly that schema
// by hand (objects, strings, integer arrays), so it needs no JSON library. Only F32 tensors are accepted; their values
// are returned in double precision, row-major as written.
#ifndef _SafeTensors_h_
#define _SafeTensors_h_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ilreco_ai {

class SafeTensors {
public:
    struct Tensor {
        std::vector<int64_t> shape;
        std::vector<double> values;   // row-major
    };

    // Reads and checks the whole file; throws std::runtime_error on any problem.
    explicit SafeTensors(const std::string& path);

    bool Has(const std::string& name) const { return m_tensors.count(name) > 0; }
    // The tensor of this name; throws when it is missing or, with a shape given, when its shape differs.
    const Tensor& Get(const std::string& name) const;
    const Tensor& Get(const std::string& name, const std::vector<int64_t>& shape) const;
    const std::map<std::string, Tensor>& Tensors() const { return m_tensors; }

    const std::map<std::string, std::string>& Metadata() const { return m_metadata; }
    // A metadata value; throws when the key is missing (MetaInt/MetaDouble also when it is no number).
    const std::string& Meta(const std::string& key) const;
    long MetaInt(const std::string& key) const;
    double MetaDouble(const std::string& key) const;

    const std::string& Path() const { return m_path; }

private:
    std::string m_path;
    std::map<std::string, Tensor> m_tensors;
    std::map<std::string, std::string> m_metadata;
};

}  // namespace ilreco_ai

#endif
