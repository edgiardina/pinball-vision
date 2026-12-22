// Thin wrapper around one ONNX model with a fixed input size.
#pragma once
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace pv {
extern Ort::Env *env;
class Net {
public:
	std::unique_ptr<Ort::Session> s;
	std::vector<int64_t> shape, outShape;
	std::vector<float> in, out;
	std::string inName, outName;
	bool onGpu = false;
	int c = 0, h = 0, w = 0, oc = 0, oh = 0, ow = 0;
	Net(const std::wstring &file, int c, int h, int w, bool gpu, std::map<std::string, int> dims = {});
	void run();
	std::string meta(const char *key);
};
}
