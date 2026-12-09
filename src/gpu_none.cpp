// Systems without a GPU backend: everything renders on the CPU.
#include "gpu.h"

std::unique_ptr<Gpu> makeGpu(const SceneArrays & /*scene*/, std::string &reason)
{
	reason = "this build has no GPU backend (only Metal, on macOS, so far)";
	return nullptr;
}

bool hasGpuDevice()
{
	return false;
}
