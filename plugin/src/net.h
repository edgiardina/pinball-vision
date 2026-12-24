// Thin wrapper around one ONNX model with a fixed input size. Nets with the same file and size share the loaded model.
#pragma once
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace pv {
extern Ort::Env *env;
struct Model { std::unique_ptr<Ort::Session> s; std::string in, out; bool onGpu = false; std::mutex mx; };
class Net {
public:
	std::shared_ptr<Model> m;
	std::vector<int64_t> shape, outShape;
	std::vector<float> in, out;
	bool onGpu = false;
	int c = 0, h = 0, w = 0, oc = 0, oh = 0, ow = 0;
	Net(const std::wstring &file, int c, int h, int w, bool gpu, std::map<std::string, int> dims = {});
	void run();
	std::string meta(const char *key);
};
}
