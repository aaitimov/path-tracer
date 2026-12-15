// The pinhole camera: which ray goes through a point of the image. src/camera.cpp sets it up;
// src/shaders.cpp fills CameraData from it.
module camera;

__extern_cpp public struct CameraData
{
	public float3 position;
	public float tanHalfFov; // of the vertical field of view
	public float3 right;
	public float aspectRatio; // width / height
	public float3 up;
	public uint width;
	public float3 forward; // from the target back towards the camera; the view is -forward
	public uint height;
}

// The unit direction of the ray through image point (x, y), where whole numbers are pixel centres
// and y grows downwards. The ray starts at camera.position.
public float3 cameraRayDirection(CameraData camera, float x, float y)
{
	const float xScreen =
		(2.0f * (x + 0.5f) / float(camera.width) - 1.0f) * camera.tanHalfFov * camera.aspectRatio;
	const float yScreen = (1.0f - 2.0f * (y + 0.5f) / float(camera.height)) * camera.tanHalfFov;
	return normalize(camera.right * xScreen + camera.up * yScreen - camera.forward);
}

// The angle one pixel spans, at the centre of the image: how fast a pixel's ray cone widens with
// distance (intersectScene).
public float pixelSpread(CameraData camera)
{
	return 2.0f * camera.tanHalfFov / float(camera.height);
}
