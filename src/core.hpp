#pragma once
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

// mathematical objects we will need
struct Vec3
{
	double x, y, z;
	Vec3()
		: x(0)
		, y(0)
		, z(0)
	{}
	Vec3(double X, double Y, double Z)
		: x(X)
		, y(Y)
		, z(Z)
	{}

	// implementing basic operations for our structure Vec3
	Vec3 operator+(const Vec3& o) const
	{
		return Vec3(x + o.x, y + o.y, z + o.z);
	}
	Vec3 operator-(const Vec3& o) const
	{
		return Vec3(x - o.x, y - o.y, z - o.z);
	}
	Vec3 operator*(double s) const
	{
		return Vec3(x * s, y * s, z * s);
	}
	Vec3 operator-() const
	{
		return Vec3(-x, -y, -z);
	}
};

inline double dot(const Vec3& a, const Vec3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b)
{
	return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

inline double norm(const Vec3& a)
{
	return std::sqrt(dot(a, a));
}

inline Vec3 normalize(const Vec3& a)
{
	double n = norm(a);
	if(n == 0)
		return a;
	return a * (1.0 / n);
}

// 4x4 identity and transformation matrices
struct Mat4
{
	double m[4][4];

	Mat4()
	{
		for(int i = 0; i < 4; i++)
			for(int j = 0; j < 4; j++)
				m[i][j] = (i == j ? 1.0 : 0.0);
	}

	static Mat4 identity()
	{
		return Mat4();
	}

	Mat4 operator*(const Mat4& B) const
	{
		Mat4 R;
		for(int i = 0; i < 4; i++)
		{
			for(int j = 0; j < 4; j++)
			{
				double s = 0;
				for(int k = 0; k < 4; k++)
					s += m[i][k] * B.m[k][j];
				R.m[i][j] = s;
			}
		}
		return R;
	}

	Vec3 transformPoint(const Vec3& p) const
	{
		double x = m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3] * 1.0;
		double y = m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3] * 1.0;
		double z = m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3] * 1.0;
		double w = m[3][0] * p.x + m[3][1] * p.y + m[3][2] * p.z + m[3][3] * 1.0;

		if(std::abs(w) < 1e-12)
			w = 1e-12;
		return Vec3(x / w, y / w, z / w);
	}

	static Mat4 translate(const Vec3& t)
	{
		Mat4 M = Mat4::identity();
		M.m[0][3] = t.x;
		M.m[1][3] = t.y;
		M.m[2][3] = t.z;
		return M;
	}

	static Mat4 scale(const Vec3& s)
	{
		Mat4 M;
		for(int i = 0; i < 4; i++)
			for(int j = 0; j < 4; j++)
				M.m[i][j] = 0;
		M.m[0][0] = s.x;
		M.m[1][1] = s.y;
		M.m[2][2] = s.z;
		M.m[3][3] = 1.0;
		return M;
	}

	static Mat4 rotate_x(double a)
	{
		Mat4 M = Mat4::identity();
		double c = cos(a), s = sin(a);
		M.m[1][1] = c;
		M.m[1][2] = -s;
		M.m[2][1] = s;
		M.m[2][2] = c;
		return M;
	}

	static Mat4 rotate_y(double a)
	{
		Mat4 M = Mat4::identity();
		double c = cos(a), s = sin(a);
		M.m[0][0] = c;
		M.m[0][2] = s;
		M.m[2][0] = -s;
		M.m[2][2] = c;
		return M;
	}

	static Mat4 rotate_z(double a)
	{
		Mat4 M = Mat4::identity();
		double c = cos(a), s = sin(a);
		M.m[0][0] = c;
		M.m[0][1] = -s;
		M.m[1][0] = s;
		M.m[1][1] = c;
		return M;
	}
};

// wavefront object loader and model data
struct EdgePair
{
	int a, b;
	EdgePair(int A, int B)
	{
		if(A <= B)
		{
			a = A;
			b = B;
		}
		else
		{
			a = B;
			b = A;
		}
	}
	bool operator==(EdgePair const& o) const
	{
		return a == o.a && b == o.b;
	}
};

struct EdgeHash
{
	size_t operator()(const EdgePair& e) const noexcept
	{
		return std::hash<long long>()(((long long)e.a << 32) ^ (long long)e.b);
	}
};

struct Model
{
	std::vector<Vec3> verts; // 0-based
	std::vector<std::pair<int, int>> edges; // pairs of indices (0-based)
	bool loadFromOBJ(const std::string& path)
	{
		std::ifstream ifs(path);
		if(!ifs.is_open())
		{
			std::cerr << "Failed to open " << path << "\n";
			return false;
		}
		verts.clear();
		edges.clear();
		std::unordered_set<EdgePair, EdgeHash> eSet;
		std::string line;
		while(std::getline(ifs, line))
		{
			if(line.size() == 0)
				continue;
			if(line[0] == '#')
				continue;
			std::istringstream iss(line);
			std::string prefix;
			iss >> prefix;
			if(prefix == "v")
			{
				double x, y, z;
				iss >> x >> y >> z;
				verts.emplace_back(x, y, z);
			}
			else if(prefix == "f")
			{
				std::vector<int> idx;
				std::string token;
				while(iss >> token)
				{
					size_t p = token.find('/');
					std::string a = (p == std::string::npos) ? token : token.substr(0, p);
					int vi = std::stoi(a);
					if(vi < 0)
						vi = (int)verts.size() + vi + 1;
					idx.push_back(vi - 1);
				}
				if(idx.size() >= 2)
				{
					for(size_t i = 0; i < idx.size(); ++i)
					{
						int a = idx[i];
						int b = idx[(i + 1) % idx.size()];
						EdgePair ep(a, b);
						if(eSet.insert(ep).second)
						{
							edges.emplace_back(ep.a, ep.b);
						}
					}
				}
			}
		}
		std::cerr << "Loaded model: " << verts.size() << " verts, " << edges.size()
				  << " unique edges\n";
		return true;
	}
};

// camera and view mechanics
struct Camera
{
	Vec3 P; // position
	Vec3 T; // target
	Vec3 up;
	// computed axes
	Vec3 cx, cy, cz;
	Mat4 view; // 4x4 view matrix (row-major) such that view * world_point gives camera coords

	void lookAt(const Vec3& pos, const Vec3& target, const Vec3& upVec)
	{
		P = pos;
		T = target;
		up = upVec;

		// forward = normalized(target - eye)
		Vec3 f = normalize(Vec3(T.x - P.x, T.y - P.y, T.z - P.z));

		Vec3 upv = upVec;
		Vec3 s = cross(f, upv);
		if(norm(s) < 1e-6)
		{
			// forward is nearly parallel to upVec; choose an alternate up
			if(std::fabs(f.z) < 0.999)
				upv = Vec3(0, 0, 1);
			else
				upv = Vec3(0, 1, 0);
			s = cross(f, upv);
		}
		s = normalize(s);
		Vec3 u = cross(s, f); // already orthogonal

		//view matrix V (row-major) such that V * [x y z 1]^T gives camera coords
		Mat4 V;
		for(int i = 0; i < 4; i++)
			for(int j = 0; j < 4; j++)
				V.m[i][j] = 0;

		// row 0 = s^T, row0[3] = -dot(s, P)
		V.m[0][0] = s.x;
		V.m[0][1] = s.y;
		V.m[0][2] = s.z;
		V.m[0][3] = -(s.x * P.x + s.y * P.y + s.z * P.z);

		// row 1 = u^T, row1[3] = -dot(u, P)
		V.m[1][0] = u.x;
		V.m[1][1] = u.y;
		V.m[1][2] = u.z;
		V.m[1][3] = -(u.x * P.x + u.y * P.y + u.z * P.z);

		// row 2 = f^T, row2[3] = -dot(f, P)
		// z = dot(f, p - P)
		V.m[2][0] = f.x;
		V.m[2][1] = f.y;
		V.m[2][2] = f.z;
		V.m[2][3] = -(f.x * P.x + f.y * P.y + f.z * P.z);

		V.m[3][0] = 0;
		V.m[3][1] = 0;
		V.m[3][2] = 0;
		V.m[3][3] = 1;
		view = V;

		cx = s;
		cy = u;
		cz = f;
	}

	// transform a world point to camera-local coords
	Vec3 worldToCamera(const Vec3& p) const
	{
		// apply view matrix V to point p
		double x = view.m[0][0] * p.x + view.m[0][1] * p.y + view.m[0][2] * p.z + view.m[0][3];
		double y = view.m[1][0] * p.x + view.m[1][1] * p.y + view.m[1][2] * p.z + view.m[1][3];
		double z = view.m[2][0] * p.x + view.m[2][1] * p.y + view.m[2][2] * p.z + view.m[2][3];
		return Vec3(x, y, z);
	}
};

// projection
enum class ProjectionMode
{
	Perspective,
	Orthographic
};

// parametric line clipping against z=nearPlane (camera space)
inline bool
clipLineAgainstNearPlane(Vec3 a_cam, Vec3 b_cam, double nearPlane, Vec3& a_out, Vec3& b_out)
{
	double za = a_cam.z, zb = b_cam.z;
	// both behind camera / too close
	if(za <= nearPlane && zb <= nearPlane)
		return false;
	if(za > nearPlane && zb > nearPlane)
	{
		a_out = a_cam;
		b_out = b_cam;
		return true;
	}
	// find t where z(t) = nearPlane, point = a + t*(b-a)
	double t = (nearPlane - za) / (zb - za);
	// clamp t in [0,1]
	t = std::max(0.0, std::min(1.0, t));
	Vec3 p;
	p.x = a_cam.x + t * (b_cam.x - a_cam.x);
	p.y = a_cam.y + t * (b_cam.y - a_cam.y);
	p.z = nearPlane;
	if(za <= nearPlane)
	{ // if a is clipped away -> replace a
		a_out = p;
		b_out = b_cam;
	}
	else
	{ // b is clipped away
		a_out = a_cam;
		b_out = p;
	}
	return true;
}

// clip against far plane
inline bool
clipLineAgainstFarPlane(Vec3 a_cam, Vec3 b_cam, double farPlane, Vec3& a_out, Vec3& b_out)
{
	double za = a_cam.z, zb = b_cam.z;
	// both beyond far plane
	if(za >= farPlane && zb >= farPlane)
		return false;
	if(za < farPlane && zb < farPlane)
	{
		a_out = a_cam;
		b_out = b_cam;
		return true;
	}

	// find t where z(t) = farPlane
	double t = (farPlane - za) / (zb - za);
	t = std::max(0.0, std::min(1.0, t));
	Vec3 p;
	p.x = a_cam.x + t * (b_cam.x - a_cam.x);
	p.y = a_cam.y + t * (b_cam.y - a_cam.y);
	p.z = farPlane;

	if(za >= farPlane)
	{
		a_out = p;
		b_out = b_cam;
	}
	else
	{
		a_out = a_cam;
		b_out = p;
	}
	return true;
}

// project a camera-space point to NDC ([-1,1]) using simple perspective onto z=1 plane
// ndc_out.z is normalized depth in [-1,1]
inline bool projectToNDC(const Vec3& p_cam,
						 ProjectionMode mode,
						 double fov_y_rad,
						 double aspect,
						 double ortho_scale,
						 double nearPlane,
						 double farPlane,
						 Vec3& ndc_out)
{
	// require positive z in camera-space
	if(p_cam.z <= 0.0)
		return false;

	if(mode == ProjectionMode::Orthographic)
	{
		// orthographic: map x,y using ortho_scale and aspect
		double sx = ortho_scale * aspect;
		double sy = ortho_scale;
		ndc_out.x = p_cam.x / sx;
		ndc_out.y = p_cam.y / sy;
		// linear depth mapping to [-1,1]
		ndc_out.z = 2.0 * ((p_cam.z - nearPlane) / (farPlane - nearPlane)) - 1.0;
		return true;
	}
	else
	{
		double tanHalf = std::tan(fov_y_rad * 0.5);
		ndc_out.x = p_cam.x / (aspect * tanHalf * p_cam.z);
		ndc_out.y = p_cam.y / (tanHalf * p_cam.z);
		// clip-space depth mapped to [-1,1] linearly
		ndc_out.z = 2.0 * ((p_cam.z - nearPlane) / (farPlane - nearPlane)) - 1.0;
		return true;
	}
}

// map NDC [-1,1] to pixel coordinates (0..w-1, 0..h-1)
inline void ndcToPixel(const Vec3& ndc, int w, int h, double& px, double& py)
{
	px = (ndc.x * 0.5 + 0.5) * (double)(w);
	// flip y so NDC +1 -> top (y=0)
	py = (1.0 - (ndc.y * 0.5 + 0.5)) * (double)(h);
}

// this function applies model transform, camera view, clipping (near/far), and projection.
inline void produceLineSegmentsNDC(const Model& model,
								   const Mat4& modelTransform,
								   const Camera& cam,
								   ProjectionMode projMode,
								   double fov_y_rad,
								   double aspect,
								   double ortho_scale,
								   double nearPlane,
								   double farPlane,
								   std::vector<std::pair<Vec3, Vec3>>& outSegments)
{
	outSegments.clear();
	const auto& verts = model.verts;

	// transform all verts to world -> camera
	std::vector<Vec3> verts_cam(verts.size());
	for(size_t i = 0; i < verts.size(); ++i)
	{
		Vec3 w = modelTransform.transformPoint(verts[i]);
		verts_cam[i] = cam.worldToCamera(w);
	}

	for(const auto& e : model.edges)
	{
		Vec3 a_cam = verts_cam[e.first];
		Vec3 b_cam = verts_cam[e.second];

		// First clip against near plane
		Vec3 a_near, b_near;
		bool nearOk = clipLineAgainstNearPlane(a_cam, b_cam, nearPlane, a_near, b_near);
		if(!nearOk)
			continue;

		// Then clip against far plane
		Vec3 a_far, b_far;
		bool farOk = clipLineAgainstFarPlane(a_near, b_near, farPlane, a_far, b_far);
		if(!farOk)
			continue;

		Vec3 a_ndc, b_ndc;
		if(!projectToNDC(
			   a_far, projMode, fov_y_rad, aspect, ortho_scale, nearPlane, farPlane, a_ndc))
			continue;
		if(!projectToNDC(
			   b_far, projMode, fov_y_rad, aspect, ortho_scale, nearPlane, farPlane, b_ndc))
			continue;

		// Reject if coordinates are NaN or too huge
		if(!std::isfinite(a_ndc.x) || !std::isfinite(a_ndc.y) || !std::isfinite(b_ndc.x) ||
		   !std::isfinite(b_ndc.y))
			continue;

		// clamp xy to some reasonable bounds to avoid sending wildly-off segments
		if(std::abs(a_ndc.x) > 1e6 || std::abs(a_ndc.y) > 1e6)
			continue;
		if(std::abs(b_ndc.x) > 1e6 || std::abs(b_ndc.y) > 1e6)
			continue;

		outSegments.emplace_back(a_ndc, b_ndc);
	}
}
