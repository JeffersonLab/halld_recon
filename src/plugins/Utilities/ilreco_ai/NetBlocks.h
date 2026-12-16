// NetBlocks: the layers the calorimeter networks of this plugin are built from, in plain C++ and double precision.
//
// A linear map and a layer norm with the conventions of torch.nn.Linear and torch.nn.LayerNorm, and the pre-norm
// transformer encoder layer of torch.nn.TransformerEncoderLayer (norm_first=True, ReLU, no dropout), optionally with an
// additive term per head and pair of hits in the attention logits. Weights are read from a SafeTensors file under the
// parameter names of the PyTorch modules. Matrices are row-major std::vector<double>.
#ifndef _NetBlocks_h_
#define _NetBlocks_h_

#include <string>
#include <vector>

#include "SafeTensors.h"

namespace ilreco_ai {
namespace blocks {

struct Linear {   // y = W x + b, W is (d_out x d_in) row-major as in torch.nn.Linear; no bias when b is empty
    int d_in = 0, d_out = 0;
    std::vector<double> w, b;
};
struct LayerNorm { std::vector<double> w, b; };
struct EncoderLayer {
    Linear in_proj, out_proj, linear1, linear2;   // in_proj: rows of q, then k, then v
    LayerNorm norm1, norm2;
};

// Readers; `what` names the network in error messages. A linear map read without bias must have none in the file.
Linear ReadLinear(const SafeTensors& f, const std::string& name, int d_in, int d_out, bool bias, const std::string& what);
LayerNorm ReadLayerNorm(const SafeTensors& f, const std::string& name, int d);
EncoderLayer ReadEncoderLayer(const SafeTensors& f, const std::string& prefix, int d_model, int d_ff, const std::string& what);

// y (n x d_out) = x (n x d_in) W^T + b
void Apply(const Linear& l, const std::vector<double>& x, int n, std::vector<double>& y);
// One row: y (d_out) = W x + b, then ReLU when asked.
void ApplyRow(const Linear& l, const double* x, double* y, bool relu);
// torch.nn.LayerNorm over the last dimension of x (n x d), in place: biased variance, eps 1e-5.
void Normalize(const LayerNorm& ln, std::vector<double>& x, int n, int d);
// One pre-norm encoder layer on h (n x d_model), in place: h += attention(norm1(h)); h += feed-forward(norm2(h)).
// All hits attend to each other. attn_bias: empty, or heads x n x n (head, query hit, key hit), added to the scaled
// attention logits before the softmax.
void Encode(const EncoderLayer& e, std::vector<double>& h, int n, int d_model, int n_heads, const std::vector<double>& attn_bias = {});

}  // namespace blocks
}  // namespace ilreco_ai

#endif
