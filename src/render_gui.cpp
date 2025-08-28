#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#define GL_SILENCE_DEPRECATION
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "core.hpp"

// load shader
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

// SHADERS
//-----------------------------------------------------------------------
const char* vsrc = R"GLSL(
    #version 330 core
    layout(location = 0) in vec3 aPos;
    void main(){ gl_Position = vec4(aPos.x, aPos.y, aPos.z, 1.0);}
)GLSL";

const char* fsrc = R"GLSL(
    #version 330 core
    out vec4 FragColor;
    uniform vec3 uColor;
    void main(){ FragColor = vec4(uColor,1.0); }
)GLSL";
//-----------------------------------------------------------------------

struct AppState
{
	Model model;
	Mat4 modelTransform;
	Camera cam;

	ProjectionMode proj = ProjectionMode::Perspective;
	double fov = 60.0 * M_PI / 180.0;
	double ortho_scale = 1.0;
	double nearPlane = 0.01;
	double farPlane = 1000.0;

	int winW = 800, winH = 600;

	Vec3 camPos = Vec3(0.0, 0.0, 3.0); // initial camera position
	float yaw = 0.0f; // rotation around Y in radians
	float pitch = 0.0f; // rotation up/down in radians
	float moveSpeed = 3.0f;
	float mouseSensitivity = 1.5f;

	// mouse bookkeeping
	double lastX = 0, lastY = 0;
	bool firstMouse = true;

	// timing
	double lastTime = 0.0;
} app;

void updateCameraFromAngles()
{
	// compute forward from yaw & pitch (standard FPS camera)
	float cy = cosf(app.yaw), sy = sinf(app.yaw);
	float cp = cosf(app.pitch), sp = sinf(app.pitch);

	// x = cos(pitch)*sin(yaw), y = sin(pitch), z = cos(pitch)*cos(yaw)
	Vec3 forward(cp * sy, // x
				 sp, // y
				 cp * cy // z
	);

	// normalize
	double fnorm = norm(forward);
	if(fnorm > 1e-9)
		forward = forward * (1.0 / fnorm);

	Vec3 lookTarget = app.camPos + forward;
	app.cam.lookAt(app.camPos, lookTarget, Vec3(0, 1, 0));
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos)
{
	AppState* a = reinterpret_cast<AppState*>(glfwGetWindowUserPointer(window));
	if(glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
	{
		if(a->firstMouse)
		{
			a->lastX = xpos;
			a->lastY = ypos;
			a->firstMouse = false;
			return;
		}

		double dx = xpos - a->lastX;
		double dy = ypos - a->lastY;
		a->lastX = xpos;
		a->lastY = ypos;

		// Use sensitivity scaled by an empirical factor
		a->yaw += float(dx * 0.0025 * a->mouseSensitivity);
		a->pitch -= float(dy * 0.0025 * a->mouseSensitivity);

		const float pitchLimit = 89.0f * (3.14159265f / 180.0f);
		if(a->pitch > pitchLimit)
			a->pitch = pitchLimit;
		if(a->pitch < -pitchLimit)
			a->pitch = -pitchLimit;

		updateCameraFromAngles();
	}
	else
	{
		a->firstMouse = true;
	}
}

static void framebuffer_size_callback(GLFWwindow* window, int width, int height)
{
	app.winW = width;
	app.winH = height;
	glViewport(0, 0, width, height);
}

static void scroll_callback(GLFWwindow* w, double xoff, double yoff)
{
	// Move the camera forward/back along its forward direction (zoom)
	Vec3 forward;
	{
		float cy = cosf(app.yaw), sy = sinf(app.yaw);
		float cp = cosf(app.pitch), sp = sinf(app.pitch);
		forward = Vec3(cp * sy, sp, cp * cy);
		double len = norm(forward);
		if(len > 1e-9)
			forward = forward * (1.0 / len);
	}
	const float zoomStep = 0.5f;
	app.camPos = app.camPos + forward * (float)(-yoff * zoomStep);
	updateCameraFromAngles();
}

int main(int argc, char** argv)
{
	if(argc < 2)
	{
		std::cout << "Usage: render-gui <model.obj>\n";
		return 1;
	}

	std::string modelPath = argv[1];
	if(!app.model.loadFromOBJ(modelPath))
		return 2;

	// center and scale model to fit view
	if(!app.model.verts.empty())
	{
		Vec3 minV(1e30f, 1e30f, 1e30f);
		Vec3 maxV(-1e30f, -1e30f, -1e30f);
		for(const auto& v : app.model.verts)
		{
			minV.x = std::min(minV.x, v.x);
			minV.y = std::min(minV.y, v.y);
			minV.z = std::min(minV.z, v.z);
			maxV.x = std::max(maxV.x, v.x);
			maxV.y = std::max(maxV.y, v.y);
			maxV.z = std::max(maxV.z, v.z);
		}
		Vec3 center = (minV + maxV) * 0.5f;
		Vec3 extent = maxV - minV;
		float maxExtent = std::max(std::max(extent.x, extent.y), extent.z);
		float s = (maxExtent > 0.0f) ? (2.0f / maxExtent) : 1.0f;
		app.modelTransform =
			Mat4::scale(Vec3(s, s, s)) * Mat4::translate(Vec3(-center.x, -center.y, -center.z));
	}

	// initial camera setup
	app.camPos = Vec3(0.0, 0.2, -1.2);
	app.yaw = 0.0f;
	app.pitch = 0.0f;
	updateCameraFromAngles();

	if(!glfwInit())
	{
		std::cerr << "glfwInit failed\n";
		return -1;
	}
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
	GLFWwindow* window = glfwCreateWindow(app.winW, app.winH, "Wireframe Viewer", nullptr, nullptr);
	if(!window)
	{
		std::cerr << "Failed to create GLFW window\n";
		glfwTerminate();
		return -1;
	}
	glfwMakeContextCurrent(window);
	if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		std::cerr << "gladLoadGLLoader failed\n";
		return -1;
	}

	glEnable(GL_LINE_SMOOTH);
	glEnable(GL_DEPTH_TEST);
	GLuint program = buildProgram(vsrc, fsrc);
	GLint uColorLoc = glGetUniformLocation(program, "uColor");

	GLuint vao, vbo;
	glGenVertexArrays(1, &vao);
	glGenBuffers(1, &vbo);

	// set up callbacks
	glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
	glfwSetScrollCallback(window, scroll_callback);
	glfwSetCursorPosCallback(window, mouse_callback);

	// capture cursor by default (toggle with ESC)
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	if(glfwRawMouseMotionSupported())
	{
		glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
	}

	glfwSetWindowUserPointer(window, &app);

	// get window center for initial cursor position
	int ww, wh;
	glfwGetWindowSize(window, &ww, &wh);
	app.lastX = ww / 2.0;
	app.lastY = wh / 2.0;
	glfwSetCursorPos(window, app.lastX, app.lastY);
	app.firstMouse = true;

	// start time
	app.lastTime = glfwGetTime();

	glEnable(GL_LINE_SMOOTH);
	glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_DEPTH_TEST);

	while(!glfwWindowShouldClose(window))
	{

		double now = glfwGetTime();
		double dt = now - app.lastTime;
		if(dt < 0)
			dt = 0;
		app.lastTime = now;

		glfwPollEvents();

		// press ESC to toggle cursor capture
		static bool cursorCaptured = true;
		if(glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
		{
			cursorCaptured = !cursorCaptured;
			glfwSetInputMode(
				window, GLFW_CURSOR, cursorCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
			app.firstMouse = true;

			while(glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
			{
				glfwPollEvents();
			}
		}

		// camera rotation using arrow keys
		const float angSpeed = 1.5f; // radians per second base
		if(glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)
			app.yaw += angSpeed * (float)dt * app.mouseSensitivity;
		if(glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS)
			app.yaw -= angSpeed * (float)dt * app.mouseSensitivity;
		if(glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)
			app.pitch += angSpeed * (float)dt * app.mouseSensitivity;
		if(glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)
			app.pitch -= angSpeed * (float)dt * app.mouseSensitivity;
		// clamp pitch
		const float pitchLimit = 89.0f * (3.14159265f / 180.0f);
		if(app.pitch > pitchLimit)
			app.pitch = pitchLimit;
		if(app.pitch < -pitchLimit)
			app.pitch = -pitchLimit;

		// calculating forward vector from yaw/pitch
		float cy = cosf(app.yaw), sy = sinf(app.yaw);
		float cp = cosf(app.pitch), sp = sinf(app.pitch);
		Vec3 forward(cp * sy, sp, cp * cy); // corrected FPS forward

		Vec3 worldUp(0, 1, 0);
		Vec3 right = cross(forward, worldUp);
		double rn = norm(right);
		if(rn > 1e-6)
			right = right * (1.0 / rn);

		float movement = app.moveSpeed * (float)dt;

		// WASD movement
		if(glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
			app.camPos = app.camPos + forward * movement;
		if(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
			app.camPos = app.camPos - forward * movement;
		if(glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
			app.camPos = app.camPos - right * movement;
		if(glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
			app.camPos = app.camPos + right * movement;

		// up and down: SPACE and CTRL
		if(glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)
			app.camPos = app.camPos + worldUp * movement;
		if(glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS)
			app.camPos = app.camPos - worldUp * movement;

		updateCameraFromAngles();

		// compute segments in NDC
		std::vector<std::pair<Vec3, Vec3>> segs;
		double aspect = double(app.winW) / double(app.winH);
		produceLineSegmentsNDC(app.model,
							   app.modelTransform,
							   app.cam,
							   app.proj,
							   app.fov,
							   aspect,
							   app.ortho_scale,
							   app.nearPlane,
							   app.farPlane,
							   segs);

		// build clip-space positions (x,y,z) where z in [-1,1]
		std::vector<float> data;
		data.reserve(segs.size() * 2 * 3);
		for(auto& s : segs)
		{
			data.push_back((float)s.first.x);
			data.push_back((float)s.first.y);
			data.push_back((float)s.first.z);
			data.push_back((float)s.second.x);
			data.push_back((float)s.second.y);
			data.push_back((float)s.second.z);
		}

		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER,
					 data.size() * sizeof(float),
					 data.empty() ? nullptr : data.data(),
					 GL_DYNAMIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);

		// black color background
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

		glUseProgram(program);
		glUniform3f(uColorLoc, 0.9f, 0.9f, 0.9f);

		glBindVertexArray(vao);
		glLineWidth(1.0f);

		// draw lines
		glDrawArrays(GL_LINES, 0, (GLsizei)(data.size() / 3));

		// status text via window title
		std::ostringstream ss;
		ss << "Wireframe: verts=" << app.model.verts.size() << " edges=" << app.model.edges.size()
		   << "  proj=" << (app.proj == ProjectionMode::Perspective ? "persp" : "ortho")
		   << "  pos=(" << app.camPos.x << "," << app.camPos.y << "," << app.camPos.z << ")"
		   << "  yaw=" << app.yaw << " pitch=" << app.pitch;
		glfwSetWindowTitle(window, ss.str().c_str());

		glfwSwapBuffers(window);
	}

	glDeleteBuffers(1, &vbo);
	glDeleteVertexArrays(1, &vao);
	glDeleteProgram(program);
	glfwDestroyWindow(window);
	glfwTerminate();
	return 0;
}
