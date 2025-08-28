#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define GL_SILENCE_DEPRECATION
#include <glad/glad.h>
#include <GLFW/glfw3.h>


#include <cctype>
#include <filesystem>
namespace fs = std::filesystem;
#include "core.hpp"

struct Color
{
	double r, g, b;
	Color()
		: r(0)
		, g(0)
		, b(0)
	{}
	Color(double R, double G, double B)
		: r(R)
		, g(G)
		, b(B)
	{}
};

static Color lerpColor(const Color& a, const Color& b, double t)
{
	return Color(a.r * (1.0 - t) + b.r * t, a.g * (1.0 - t) + b.g * t, a.b * (1.0 - t) + b.b * t);
}

static void clamp01(double& v)
{
	if(v < 0.0)
		v = 0.0;
	if(v > 1.0)
		v = 1.0;
}

static GLuint compileShader(GLenum type, const char* src)
{
	GLuint s = glCreateShader(type);
	glShaderSource(s, 1, &src, nullptr);
	glCompileShader(s);
	GLint ok;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if(!ok)
	{
		char buf[1024];
		glGetShaderInfoLog(s, 1024, nullptr, buf);
		std::cerr << "Shader compile error:\n" << buf << "\n";
	}
	return s;
}
static GLuint buildProgram(const char* vsrc, const char* fsrc)
{
	GLuint v = compileShader(GL_VERTEX_SHADER, vsrc);
	GLuint f = compileShader(GL_FRAGMENT_SHADER, fsrc);
	GLuint p = glCreateProgram();
	glAttachShader(p, v);
	glAttachShader(p, f);
	glLinkProgram(p);
	GLint ok;
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if(!ok)
	{
		char buf[1024];
		glGetProgramInfoLog(p, 1024, nullptr, buf);
		std::cerr << "Link error:\n" << buf << "\n";
	}
	glDeleteShader(v);
	glDeleteShader(f);
	return p;
}

// tiny unused shader sources (we do CPU raster)
const char* vsrc = R"GLSL(
    #version 330 core
    layout(location = 0) in vec3 aPos;
    void main(){ gl_Position = vec4(aPos,1.0); }
)GLSL";
const char* fsrc = R"GLSL(
    #version 330 core
    out vec4 FragColor;
    uniform vec3 uColor;
    void main(){ FragColor = vec4(uColor,1.0); }
)GLSL";

// clamp utility
static inline int iClamp(int v, int lo, int hi)
{
	if(v < lo)
		return lo;
	if(v > hi)
		return hi;
	return v;
}

// clip a segment in camera space against near/far planes and also produce interpolated colors.
// returns false if the segment is fully clipped away.
static bool clip_segment_camera_space(Vec3 a_cam,
									  Vec3 b_cam,
									  Color a_col,
									  Color b_col,
									  double nearPlane,
									  double farPlane,
									  Vec3& a_out,
									  Vec3& b_out,
									  Color& acol_out,
									  Color& bcol_out)
{
	// start with a and b
	Vec3 A = a_cam, B = b_cam;
	Color CA = a_col, CB = b_col;

	// near-plane clipping (z must be > nearPlane to be kept)
	double za = A.z, zb = B.z;
	if(za <= nearPlane && zb <= nearPlane)
		return false;
	if(za <= nearPlane && zb > nearPlane)
	{
		double t = (nearPlane - za) / (zb - za);
		if(!std::isfinite(t))
			return false;
		if(t < 0.0)
			t = 0.0;
		if(t > 1.0)
			t = 1.0;
		A.x = A.x + t * (B.x - A.x);
		A.y = A.y + t * (B.y - A.y);
		A.z = nearPlane;
		CA = lerpColor(CA, CB, t);
		za = A.z;
	}
	else if(za > nearPlane && zb <= nearPlane)
	{
		double t = (nearPlane - za) / (zb - za);
		if(!std::isfinite(t))
			return false;
		if(t < 0.0)
			t = 0.0;
		if(t > 1.0)
			t = 1.0;
		B.x = A.x + t * (B.x - A.x);
		B.y = A.y + t * (B.y - A.y);
		B.z = nearPlane;
		CB = lerpColor(CA, CB, t);
		zb = B.z;
	}

	// far-plane clipping (z must be < farPlane to be kept)
	za = A.z;
	zb = B.z;
	if(za >= farPlane && zb >= farPlane)
		return false;
	if(za >= farPlane && zb < farPlane)
	{
		double t = (farPlane - za) / (zb - za);
		if(!std::isfinite(t))
			return false;
		if(t < 0.0)
			t = 0.0;
		if(t > 1.0)
			t = 1.0;
		A.x = A.x + t * (B.x - A.x);
		A.y = A.y + t * (B.y - A.y);
		A.z = farPlane;
		CA = lerpColor(CA, CB, t);
	}
	else if(za < farPlane && zb >= farPlane)
	{
		double t = (farPlane - za) / (zb - za);
		if(!std::isfinite(t))
			return false;
		if(t < 0.0)
			t = 0.0;
		if(t > 1.0)
			t = 1.0;
		B.x = A.x + t * (B.x - A.x);
		B.y = A.y + t * (B.y - A.y);
		B.z = farPlane;
		CB = lerpColor(CA, CB, t);
	}

	a_out = A;
	b_out = B;
	acol_out = CA;
	bcol_out = CB;
	return true;
}

int main(int argc, char** argv)
{
	if(argc < 5)
	{
		std::cout << "Usage: render-to-file model.obj camX camY camZ [persp|perspective|p | "
					 "ortho|orthographic|o] [output.png]\n";
		std::cout << "Example: ./render-to-file ../assets/monkey.obj -4 -3 2 ortho out.png\n";
		return 1;
	}

	std::string modelPath = argv[1];
	double camX = atof(argv[2]);
	double camY = atof(argv[3]);
	double camZ = atof(argv[4]);

	std::string projModeStr = (argc > 5) ? argv[5] : "persp";
	std::string outPathArg = (argc > 6) ? argv[6] : "out.png";

	std::string projLower;
	projLower.reserve(projModeStr.size());
	for(char c : projModeStr)
		projLower.push_back(static_cast<char>(std::tolower((unsigned char)c)));

	ProjectionMode proj;
	if(projLower == "ortho" || projLower == "orthographic" || projLower == "o")
	{
		proj = ProjectionMode::Orthographic;
	}
	else if(projLower == "persp" || projLower == "perspective" || projLower == "p")
	{
		proj = ProjectionMode::Perspective;
	}
	else
	{
		std::cerr << "Warning: unknown projection mode '" << projModeStr
				  << "', defaulting to perspective.\n";
		proj = ProjectionMode::Perspective;
	}

	fs::path resultDir = fs::path("..") / "result";
	std::error_code ec;
	if(!fs::exists(resultDir))
	{
		if(!fs::create_directories(resultDir, ec))
		{
			std::cerr << "Warning: failed to create directory '" << resultDir.string()
					  << "': " << ec.message() << "\n"
					  << "Falling back to current directory for output.\n";
			resultDir = fs::path(".");
		}
	}

	fs::path outArgPath(outPathArg);
	fs::path outFile = resultDir / outArgPath.filename();
	std::string outPath = outFile.string();

	std::cout << "Output image will be written to: " << outPath << "\n";

	Model model;
	if(!model.loadFromOBJ(modelPath))
		return 2;

	if(!glfwInit())
	{
		std::cerr << "glfwInit failed\n";
		return -1;
	}

	glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	const int W = 1200, H = 900;
	GLFWwindow* win = glfwCreateWindow(W, H, "offscreen", nullptr, nullptr);
	if(!win)
	{
		std::cerr << "Failed to create hidden window\n";
		glfwTerminate();
		return -1;
	}
	glfwMakeContextCurrent(win);
	if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		std::cerr << "gladLoadGLLoader failed\n";
		return -1;
	}

	GLuint program = buildProgram(vsrc, fsrc);
	(void)program;

	Mat4 modelTransform = Mat4::identity();
	if(!model.verts.empty())
	{
		Vec3 minV(1e30f, 1e30f, 1e30f);
		Vec3 maxV(-1e30f, -1e30f, -1e30f);
		for(const auto& v : model.verts)
		{
			minV.x = std::min(minV.x, v.x);
			minV.y = std::min(minV.y, v.y);
			minV.z = std::min(minV.z, v.z);
			maxV.x = std::max(maxV.x, v.x);
			maxV.y = std::max(maxV.y, v.y);
			maxV.z = std::max(maxV.z, v.z);
		}
		Vec3 center = (minV + maxV) * 0.5;
		Vec3 extent = maxV - minV;
		double maxExtent = std::max(std::max(extent.x, extent.y), extent.z);
		double s = (maxExtent > 0.0) ? (2.0 / maxExtent) : 1.0;

		double angleY = -0.4;
		double angleX = -0.15;
		Mat4 T = Mat4::translate(Vec3(-center.x, -center.y, -center.z));
		Mat4 S = Mat4::scale(Vec3(s, s, s));
		Mat4 R = Mat4::rotate_y(angleY) * Mat4::rotate_x(angleX);
		modelTransform = R * S * T;
	}

	Camera cam;
	cam.lookAt(Vec3(camX, camY, camZ), Vec3(0, 0, 0), Vec3(0, 1, 0));

	std::vector<Vec3> verts_world(model.verts.size());
	Vec3 minW(1e30, 1e30, 1e30), maxW(-1e30, -1e30, -1e30);
	for(size_t i = 0; i < model.verts.size(); ++i)
	{
		Vec3 w = modelTransform.transformPoint(model.verts[i]);
		verts_world[i] = w;
		minW.x = std::min(minW.x, w.x);
		minW.y = std::min(minW.y, w.y);
		minW.z = std::min(minW.z, w.z);
		maxW.x = std::max(maxW.x, w.x);
		maxW.y = std::max(maxW.y, w.y);
		maxW.z = std::max(maxW.z, w.z);
	}
	Vec3 rangeW = Vec3(maxW.x - minW.x, maxW.y - minW.y, maxW.z - minW.z);
	if(rangeW.x < 1e-9)
		rangeW.x = 1.0;
	if(rangeW.y < 1e-9)
		rangeW.y = 1.0;
	if(rangeW.z < 1e-9)
		rangeW.z = 1.0;

	std::vector<Color> vertColors(model.verts.size());
	for(size_t i = 0; i < verts_world.size(); ++i)
	{
		double nx = (verts_world[i].x - minW.x) / rangeW.x;
		double ny = (verts_world[i].y - minW.y) / rangeW.y;
		double nz = (verts_world[i].z - minW.z) / rangeW.z;
		clamp01(nx);
		clamp01(ny);
		clamp01(nz);
		vertColors[i] = Color(0.2 + 0.8 * nx, 0.2 + 0.8 * ny, 0.2 + 0.8 * nz);
	}

	double fov = 60.0 * M_PI / 180.0;
	double nearPlane = 0.01;
	double farPlane = 1000.0;
	double ortho_scale = 1.0;
	double aspect = double(W) / double(H);

	std::vector<unsigned char> rgba(W * H * 4);
	std::vector<float> depth(W * H, 1.0f);

	for(const auto& e : model.edges)
	{
		int ia = e.first;
		int ib = e.second;
		Vec3 A_world = verts_world[ia];
		Vec3 B_world = verts_world[ib];
		Color CA = vertColors[ia];
		Color CB = vertColors[ib];

		Vec3 A_cam = cam.worldToCamera(A_world);
		Vec3 B_cam = cam.worldToCamera(B_world);

		Vec3 A_cam_clipped, B_cam_clipped;
		Color CA_clipped, CB_clipped;
		if(!clip_segment_camera_space(A_cam,
									  B_cam,
									  CA,
									  CB,
									  nearPlane,
									  farPlane,
									  A_cam_clipped,
									  B_cam_clipped,
									  CA_clipped,
									  CB_clipped))
		{
			continue;
		}

		Vec3 A_ndc, B_ndc;
		if(!projectToNDC(A_cam_clipped, proj, fov, aspect, ortho_scale, nearPlane, farPlane, A_ndc))
			continue;
		if(!projectToNDC(B_cam_clipped, proj, fov, aspect, ortho_scale, nearPlane, farPlane, B_ndc))
			continue;

		double ax, ay, bx, by;
		ndcToPixel(A_ndc, W, H, ax, ay);
		ndcToPixel(B_ndc, W, H, bx, by);

		double ad_norm = (A_cam_clipped.z - nearPlane) / (farPlane - nearPlane);
		double bd_norm = (B_cam_clipped.z - nearPlane) / (farPlane - nearPlane);
		if(!std::isfinite(ad_norm) || !std::isfinite(bd_norm))
			continue;
		if(ad_norm < 0.0)
			ad_norm = 0.0;
		if(ad_norm > 1.0)
			ad_norm = 1.0;
		if(bd_norm < 0.0)
			bd_norm = 0.0;
		if(bd_norm > 1.0)
			bd_norm = 1.0;

		double dx = bx - ax;
		double dy = by - ay;
		double steps = std::max(std::abs(dx), std::abs(dy));
		if(steps < 1.0)
			steps = 1.0;
		int isteps = (int)std::ceil(steps);

		for(int sstep = 0; sstep <= isteps; ++sstep)
		{
			double t = (isteps == 0) ? 0.0 : double(sstep) / double(isteps);
			double x = ax + dx * t;
			double y = ay + dy * t;

			int ix = (int)std::round(x);
			int iy = (int)std::round(y);
			if(ix < 0 || ix >= W || iy < 0 || iy >= H)
				continue;

			double depthSample = ad_norm * (1.0 - t) + bd_norm * t;
			int idx = iy * W + ix;
			if(depthSample < depth[idx])
			{
				Color c = lerpColor(CA_clipped, CB_clipped, t);
				clamp01(c.r);
				clamp01(c.g);
				clamp01(c.b);
				rgba[idx * 4 + 0] = (unsigned char)std::round(255.0 * c.r);
				rgba[idx * 4 + 1] = (unsigned char)std::round(255.0 * c.g);
				rgba[idx * 4 + 2] = (unsigned char)std::round(255.0 * c.b);
				rgba[idx * 4 + 3] = 255;
				depth[idx] = (float)depthSample;
			}
		}
	}

	for(int y = 0; y < H; y++)
	{
		for(int x = 0; x < W; x++)
		{
			int idx = y * W + x;
			if(rgba[idx * 4 + 3] == 0)
			{
				rgba[idx * 4 + 0] = (unsigned char)std::round(0.08 * 255);
				rgba[idx * 4 + 1] = (unsigned char)std::round(0.08 * 255);
				rgba[idx * 4 + 2] = (unsigned char)std::round(0.08 * 255);
				rgba[idx * 4 + 3] = 255;
			}
		}
	}

	if(!stbi_write_png(outPath.c_str(), W, H, 4, rgba.data(), W * 4))
	{
		std::cerr << "Failed to write PNG\n";
	}
	else
	{
		std::cout << "Wrote " << outPath << "\n";
	}

	glDeleteProgram(program);
	glfwDestroyWindow(win);
	glfwTerminate();
	return 0;
}
