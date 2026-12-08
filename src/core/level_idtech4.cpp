#include "core/level_idtech4.h"

#include "core/level_texture_mapping.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringView>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

double dot3(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

LevelMapVec3 axisRow(const LevelMapIdTech4Axis& axis, int row)
{
	const size_t base = static_cast<size_t>(row) * 3;
	return {axis[base], axis[base + 1], axis[base + 2], true};
}

// p' = columns * p + translation.
struct FrameAffine {
	std::array<LevelMapVec3, 3> columns {{{1, 0, 0, true}, {0, 1, 0, true}, {0, 0, 1, true}}};
	LevelMapVec3 translation {0, 0, 0, true};
};

LevelMapVec3 applyLinear(const FrameAffine& affine, const LevelMapVec3& value)
{
	const auto& a = affine.columns[0];
	const auto& b = affine.columns[1];
	const auto& c = affine.columns[2];
	return {(a.x * value.x) + (b.x * value.y) + (c.x * value.z), (a.y * value.x) + (b.y * value.y) + (c.y * value.z),
		(a.z * value.x) + (b.z * value.y) + (c.z * value.z), value.valid};
}

LevelMapVec3 applyAffine(const FrameAffine& affine, const LevelMapVec3& value)
{
	LevelMapVec3 result = applyLinear(affine, value);
	result.x += affine.translation.x;
	result.y += affine.translation.y;
	result.z += affine.translation.z;
	return result;
}

// Frame to world: local axis i lands on row i, then the origin is added.
FrameAffine toWorldAffine(const LevelMapIdTech4Frame& frame)
{
	FrameAffine affine;
	for (int row = 0; row < 3; ++row) {
		affine.columns[static_cast<size_t>(row)] = axisRow(frame.axis, row);
	}
	affine.translation = frame.origin;
	affine.translation.valid = true;
	return affine;
}

// World to frame, the inverse of a rotation being its transpose.
FrameAffine toFrameAffine(const LevelMapIdTech4Frame& frame)
{
	FrameAffine affine;
	const LevelMapVec3 r0 = axisRow(frame.axis, 0);
	const LevelMapVec3 r1 = axisRow(frame.axis, 1);
	const LevelMapVec3 r2 = axisRow(frame.axis, 2);
	affine.columns[0] = {r0.x, r1.x, r2.x, true};
	affine.columns[1] = {r0.y, r1.y, r2.y, true};
	affine.columns[2] = {r0.z, r1.z, r2.z, true};
	affine.translation = {-dot3(r0, frame.origin), -dot3(r1, frame.origin), -dot3(r2, frame.origin), true};
	return affine;
}

// idTech4 adds the entity origin to each texture vector's offset
// (idMapBrushSide::GetTextureVectors); SlopStudio's projection does not.
// `sign` +1 turns an idTech4 matrix into SlopStudio's form, -1 back again.
void applyOriginTerm(LevelMapBrushFace* face, const LevelMapVec3& origin, double sign)
{
	const auto [s, t] = levelTexturePrimitiveBasis(face->planeNormal);
	for (size_t row = 0; row < 2; ++row) {
		const double a = face->textureMatrix[(row * 3)];
		const double b = face->textureMatrix[(row * 3) + 1];
		const LevelMapVec3 vector {(s.x * a) + (t.x * b), (s.y * a) + (t.y * b), (s.z * a) + (t.z * b), true};
		face->textureMatrix[(row * 3) + 2] += sign * dot3(vector, origin);
	}
}

void includeBound(LevelMapVec3* mins, LevelMapVec3* maxs, const LevelMapVec3& point)
{
	if (!mins->valid || !maxs->valid) {
		*mins = point;
		*maxs = point;
		mins->valid = maxs->valid = true;
		return;
	}
	mins->x = std::min(mins->x, point.x);
	mins->y = std::min(mins->y, point.y);
	mins->z = std::min(mins->z, point.z);
	maxs->x = std::max(maxs->x, point.x);
	maxs->y = std::max(maxs->y, point.y);
	maxs->z = std::max(maxs->z, point.z);
}

void transformBox(LevelMapVec3* mins, LevelMapVec3* maxs, const FrameAffine& affine)
{
	if (!mins->valid || !maxs->valid) {
		return;
	}
	const LevelMapVec3 low = *mins;
	const LevelMapVec3 high = *maxs;
	LevelMapVec3 newMins;
	LevelMapVec3 newMaxs;
	for (int corner = 0; corner < 8; ++corner) {
		const LevelMapVec3 point {(corner & 1) ? high.x : low.x, (corner & 2) ? high.y : low.y, (corner & 4) ? high.z : low.z, true};
		includeBound(&newMins, &newMaxs, applyAffine(affine, point));
	}
	*mins = newMins;
	*maxs = newMaxs;
}

// `originBefore` and `originAfter` are the origins idTech4 folds into the
// texture offsets of the face as it is and as it becomes (zero in the world).
// The geometry always moves; false means a turned texture matrix could not be
// carried exactly and was kept as it was.
bool transformBrush(LevelMapBrush* brush, const FrameAffine& affine, bool turn, const LevelMapVec3& originBefore, const LevelMapVec3& originAfter)
{
	if (!brush) {
		return false;
	}
	bool texturesCarried = true;
	LevelMapBrush result = *brush;
	for (LevelMapBrushFace& face : result.faces) {
		if (!face.explicitPlane || !face.planeNormal.valid) {
			continue;
		}
		LevelMapBrushFace before = face;
		const bool carryTexture = turn && before.explicitTextureMatrix;
		if (carryTexture) {
			applyOriginTerm(&before, originBefore, 1.0);
		}
		LevelMapBrushFace after = before;
		LevelMapVec3 normal = applyLinear(affine, face.planeNormal);
		const double length = std::sqrt(dot3(normal, normal));
		if (!(length > 1e-12) || !std::isfinite(length)) {
			texturesCarried = false;
			continue;
		}
		normal.x /= length;
		normal.y /= length;
		normal.z /= length;
		normal.valid = true;
		// n.p + d = 0 and p' = A p + t give n'.p' + (d/|n| - n'.t) = 0, n' = (A n)/|A n|.
		after.planeNormal = normal;
		after.planeDistance = (face.planeDistance / length) - dot3(normal, affine.translation);
		for (LevelMapVec3* point : {&after.p0, &after.p1, &after.p2}) {
			if (point->valid) {
				*point = applyAffine(affine, *point);
			}
		}
		if (carryTexture) {
			LevelTextureAffine lock;
			lock.columns = affine.columns;
			lock.translation = affine.translation;
			if (lockTransformedLevelTexture(before, &after, lock, false, nullptr)) {
				applyOriginTerm(&after, originAfter, -1.0);
			} else {
				after.textureMatrix = face.textureMatrix;
				texturesCarried = false;
			}
		}
		face = after;
	}
	transformBox(&result.mins, &result.maxs, affine);
	*brush = result;
	return texturesCarried;
}

void transformPatch(LevelMapPatch* patch, const FrameAffine& affine)
{
	if (!patch) {
		return;
	}
	LevelMapVec3 mins;
	LevelMapVec3 maxs;
	for (LevelMapVec3& point : patch->controlPoints) {
		if (!point.valid) {
			continue;
		}
		point = applyAffine(affine, point);
		includeBound(&mins, &maxs, point);
	}
	if (mins.valid) {
		patch->mins = mins;
		patch->maxs = maxs;
	}
}

const LevelMapProperty* propertyNamed(const LevelMapEntity& entity, const QString& key)
{
	// idDict keeps the last value written for a key; a map with a key twice
	// is read the same way.
	const LevelMapProperty* found = nullptr;
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(key, Qt::CaseInsensitive) == 0) {
			found = &property;
		}
	}
	return found;
}

} // namespace

QString levelMapIdTech4LinkKind(const QString& key)
{
	if (key.compare(QStringLiteral("bind"), Qt::CaseInsensitive) == 0) {
		return QStringLiteral("bind");
	}
	if (!key.startsWith(QStringLiteral("target"), Qt::CaseInsensitive)) {
		return {};
	}
	const QStringView rest = QStringView(key).mid(6);
	for (const QChar character : rest) {
		if (!character.isDigit()) {
			return {};
		}
	}
	return QStringLiteral("target");
}

bool levelMapIdTech4IsScriptCallKey(const QString& key, bool worldspawn)
{
	const QString lowered = key.trimmed().toLower();
	if (lowered.isEmpty()) {
		return false;
	}
	if (lowered == QLatin1String("call")) {
		return true;
	}
	if (worldspawn && lowered.startsWith(QLatin1String("call"))) {
		return true;
	}
	// Quake 4 entity script callback keys (AI, spawners, vehicles, GUIs).
	if (lowered.startsWith(QLatin1String("call_")) && lowered.size() > 5) {
		return true;
	}
	if (lowered.startsWith(QLatin1String("script_")) && lowered.size() > 7
		&& lowered != QLatin1String("script_object") && lowered != QLatin1String("script_name")) {
		return true;
	}
	if (lowered.startsWith(QLatin1String("spawn_script_")) && lowered.size() > 13) {
		return true;
	}
	if (lowered == QLatin1String("enter_script") || lowered == QLatin1String("exit_script")) {
		return true;
	}
	if (lowered.startsWith(QLatin1String("gui_parm_script"))) {
		return true;
	}
	return false;
}

bool levelMapIdTech4IsEntityScriptCall(const LevelMapProperty& property, bool worldspawn, bool quake4)
{
	if (levelMapIdTech4IsScriptCallKey(property.key, worldspawn)) {
		return true;
	}
	if (!quake4) {
		return false;
	}
	const QString lowered = property.key.trimmed().toLower();
	const QString trimmedValue = property.value.trimmed();
	if (!trimmedValue.contains(QStringLiteral("::"))) {
		return false;
	}
	if (lowered.startsWith(QLatin1String("call")) && lowered.size() > 4) {
		bool allDigits = true;
		for (qsizetype i = 4; i < lowered.size(); ++i) {
			if (!lowered.at(i).isDigit()) {
				allDigits = false;
				break;
			}
		}
		if (allDigits) {
			return true;
		}
	}
	if (lowered.startsWith(QLatin1String("gui_parm"))) {
		return true;
	}
	return false;
}

void levelMapIdTech4ParseScriptCallValue(const QString& rawValue, QString* functionName, QStringList* arguments)
{
	const QStringList parts = rawValue.trimmed().split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
	if (functionName) {
		*functionName = parts.isEmpty() ? QString() : parts.first();
	}
	if (arguments) {
		*arguments = parts.size() > 1 ? parts.mid(1) : QStringList();
	}
}

QString levelMapIdTech4EntityName(const LevelMapEntity& entity)
{
	const LevelMapProperty* property = propertyNamed(entity, QLatin1String(kLevelMapIdTech4NameKey));
	return property ? property->value : QString();
}

QString levelMapIdTech4WorldspawnScriptKey(const LevelMapEntity& entity)
{
	const LevelMapProperty* property = propertyNamed(entity, QStringLiteral("script"));
	return property ? property->value.trimmed() : QString();
}

LevelMapIdTech4Axis levelMapIdTech4EntityAxis(const LevelMapEntity& entity, bool* explicitRotation)
{
	if (explicitRotation) {
		*explicitRotation = false;
	}
	if (const LevelMapProperty* rotation = propertyNamed(entity, QStringLiteral("rotation"))) {
		const QStringList parts = rotation->value.split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
		if (parts.size() >= 9) {
			LevelMapIdTech4Axis axis {};
			bool valid = true;
			for (int index = 0; index < 9 && valid; ++index) {
				bool ok = false;
				axis[static_cast<size_t>(index)] = parts.at(index).toDouble(&ok);
				valid = ok && std::isfinite(axis[static_cast<size_t>(index)]);
			}
			if (valid) {
				if (explicitRotation) {
					*explicitRotation = true;
				}
				return axis;
			}
		}
	}
	if (const LevelMapProperty* angle = propertyNamed(entity, QStringLiteral("angle"))) {
		bool ok = false;
		const double degrees = angle->value.trimmed().toDouble(&ok);
		if (ok && std::isfinite(degrees) && degrees != 0.0) {
			if (explicitRotation) {
				*explicitRotation = true;
			}
			return levelMapIdTech4YawAxis(degrees);
		}
	}
	return kLevelMapIdTech4IdentityAxis;
}

bool levelMapIdTech4AxisIsIdentity(const LevelMapIdTech4Axis& axis, double tolerance)
{
	for (size_t index = 0; index < axis.size(); ++index) {
		if (std::abs(axis[index] - kLevelMapIdTech4IdentityAxis[index]) > tolerance) {
			return false;
		}
	}
	return true;
}

QString levelMapIdTech4RotationText(const LevelMapIdTech4Axis& axis)
{
	QStringList parts;
	parts.reserve(9);
	for (const double value : axis) {
		const double clean = std::abs(value) < 1e-12 ? 0.0 : value;
		parts.push_back(QString::number(clean, 'g', 9));
	}
	return parts.join(QLatin1Char(' '));
}

LevelMapIdTech4Axis levelMapIdTech4YawAxis(double degrees)
{
	// idAngles(0, yaw, 0).ToMat3() (DOOM-3 neo/idlib/math/Angles.cpp).
	constexpr double kPi = 3.14159265358979323846;
	const double radians = degrees * kPi / 180.0;
	double sine = std::sin(radians);
	double cosine = std::cos(radians);
	// Quarter turns come out exact, as the values a map writes are.
	if (std::abs(sine) < 1e-15) { sine = 0.0; }
	if (std::abs(cosine) < 1e-15) { cosine = 0.0; }
	return {{cosine, sine, 0.0, -sine, cosine, 0.0, 0.0, 0.0, 1.0}};
}

LevelMapIdTech4Axis levelMapIdTech4MultiplyAxes(const LevelMapIdTech4Axis& a, const LevelMapIdTech4Axis& b)
{
	// Row form: a local point p maps to p * M (p as a row vector), so b then
	// a is p * b * a, whose rows are b's rows times a.
	LevelMapIdTech4Axis result {};
	for (size_t row = 0; row < 3; ++row) {
		for (size_t column = 0; column < 3; ++column) {
			double sum = 0.0;
			for (size_t k = 0; k < 3; ++k) {
				sum += b[(row * 3) + k] * a[(k * 3) + column];
			}
			result[(row * 3) + column] = sum;
		}
	}
	return result;
}

bool LevelMapIdTech4Frame::hasTurn() const
{
	return !levelMapIdTech4AxisIsIdentity(axis, 1e-9);
}

bool LevelMapIdTech4Frame::isIdentity() const
{
	return !hasTurn() && origin.x == 0.0 && origin.y == 0.0 && origin.z == 0.0;
}

bool LevelMapIdTech4Frame::sameAs(const LevelMapIdTech4Frame& other) const
{
	constexpr double kTolerance = 1e-3;
	if (std::abs(origin.x - other.origin.x) > kTolerance || std::abs(origin.y - other.origin.y) > kTolerance
		|| std::abs(origin.z - other.origin.z) > kTolerance) {
		return false;
	}
	for (size_t index = 0; index < axis.size(); ++index) {
		if (std::abs(axis[index] - other.axis[index]) > 1e-6) {
			return false;
		}
	}
	return true;
}

LevelMapIdTech4Frame levelMapIdTech4EntityFrame(const LevelMapEntity& entity, bool* turnIgnored)
{
	if (turnIgnored) {
		*turnIgnored = false;
	}
	LevelMapIdTech4Frame frame;
	if (entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
		return frame;
	}
	if (const LevelMapProperty* origin = propertyNamed(entity, QStringLiteral("origin"))) {
		const QStringList parts = origin->value.split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
		if (parts.size() >= 3) {
			bool okX = false;
			bool okY = false;
			bool okZ = false;
			const LevelMapVec3 value {parts.at(0).toDouble(&okX), parts.at(1).toDouble(&okY), parts.at(2).toDouble(&okZ), true};
			if (okX && okY && okZ && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z)) {
				frame.origin = value;
			}
		}
	}
	const LevelMapIdTech4Axis axis = levelMapIdTech4EntityAxis(entity);
	// A rotation keeps unit rows at right angles with a positive determinant.
	bool rotation = true;
	for (int row = 0; row < 3 && rotation; ++row) {
		const LevelMapVec3 a = axisRow(axis, row);
		rotation = std::abs(dot3(a, a) - 1.0) < 1e-3;
		for (int other = row + 1; other < 3 && rotation; ++other) {
			rotation = std::abs(dot3(a, axisRow(axis, other))) < 1e-3;
		}
	}
	if (rotation) {
		const LevelMapVec3 a = axisRow(axis, 0);
		const LevelMapVec3 b = axisRow(axis, 1);
		const LevelMapVec3 c = axisRow(axis, 2);
		const double determinant = (a.x * ((b.y * c.z) - (b.z * c.y))) - (a.y * ((b.x * c.z) - (b.z * c.x))) + (a.z * ((b.x * c.y) - (b.y * c.x)));
		rotation = determinant > 0.0;
	}
	if (rotation) {
		frame.axis = axis;
	} else if (turnIgnored) {
		*turnIgnored = true;
	}
	return frame;
}

bool levelMapIdTech4BrushToWorld(LevelMapBrush* brush, const LevelMapIdTech4Frame& frame)
{
	if (frame.isIdentity()) {
		return brush != nullptr;
	}
	return transformBrush(brush, toWorldAffine(frame), frame.hasTurn(), frame.origin, LevelMapVec3 {0.0, 0.0, 0.0, true});
}

bool levelMapIdTech4BrushToFrame(LevelMapBrush* brush, const LevelMapIdTech4Frame& frame)
{
	if (frame.isIdentity()) {
		return brush != nullptr;
	}
	return transformBrush(brush, toFrameAffine(frame), frame.hasTurn(), LevelMapVec3 {0.0, 0.0, 0.0, true}, frame.origin);
}

void levelMapIdTech4PatchToWorld(LevelMapPatch* patch, const LevelMapIdTech4Frame& frame)
{
	if (!frame.isIdentity()) {
		transformPatch(patch, toWorldAffine(frame));
	}
}

void levelMapIdTech4PatchToFrame(LevelMapPatch* patch, const LevelMapIdTech4Frame& frame)
{
	if (!frame.isIdentity()) {
		transformPatch(patch, toFrameAffine(frame));
	}
}

namespace {

// A key holding three numbers, as idDict::GetVector reads it.
bool vectorKey(const LevelMapEntity& entity, const QString& key, LevelMapVec3* out)
{
	const LevelMapProperty* property = propertyNamed(entity, key);
	if (!property) {
		return false;
	}
	const QStringList parts = property->value.split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
	LevelMapVec3 value {0.0, 0.0, 0.0, true};
	double* fields[] = {&value.x, &value.y, &value.z};
	for (int index = 0; index < 3; ++index) {
		bool ok = false;
		const double number = index < parts.size() ? parts.at(index).toDouble(&ok) : 0.0;
		*fields[index] = ok && std::isfinite(number) ? number : 0.0;
	}
	if (out) {
		*out = value;
	}
	return true;
}

LevelMapIdTech4Axis lightAxis(const LevelMapEntity& entity)
{
	if (const LevelMapProperty* rotation = propertyNamed(entity, QStringLiteral("light_rotation"))) {
		LevelMapEntity probe;
		probe.properties.push_back({QStringLiteral("rotation"), rotation->value, 0});
		bool explicitRotation = false;
		const LevelMapIdTech4Axis axis = levelMapIdTech4EntityAxis(probe, &explicitRotation);
		if (explicitRotation) {
			return axis;
		}
	}
	return levelMapIdTech4EntityAxis(entity);
}

} // namespace

QStringList levelMapIdTech4AssetRoots(const QString& mapPath, const QString& projectRoot)
{
	QStringList roots;
	const auto add = [&roots](const QString& folder) {
		const QString clean = QDir::cleanPath(folder);
		if (!clean.isEmpty() && !roots.contains(clean, Qt::CaseInsensitive)) {
			roots.push_back(clean);
		}
	};
	if (!mapPath.isEmpty()) {
		// maps/game/test.map: the folder above the nearest maps folder.
		QString folder = QFileInfo(mapPath).absolutePath();
		for (int depth = 0; depth < 8 && !folder.isEmpty(); ++depth) {
			const QFileInfo info(folder);
			if (info.fileName().compare(QStringLiteral("maps"), Qt::CaseInsensitive) == 0) {
				add(info.absolutePath());
				break;
			}
			const QString parent = info.absolutePath();
			if (parent == folder) {
				break;
			}
			folder = parent;
		}
	}
	if (!projectRoot.isEmpty()) {
		add(QFileInfo(projectRoot).absoluteFilePath());
	}
	return roots;
}

LevelMapIdTech4Curve levelMapIdTech4EntityCurve(const LevelMapEntity& entity)
{
	LevelMapIdTech4Curve curve;
	const LevelMapProperty* found = nullptr;
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.startsWith(QStringLiteral("curve_"), Qt::CaseInsensitive)) {
			found = &property;
			break;
		}
	}
	if (!found) {
		return curve;
	}
	curve.key = found->key;
	curve.type = found->key.mid(6);
	LevelMapVec3 origin {0.0, 0.0, 0.0, true};
	vectorKey(entity, QStringLiteral("origin"), &origin);
	// "N ( x y z ... )": split the parentheses off as tokens of their own.
	QString value = found->value;
	value.replace(QLatin1Char('('), QStringLiteral(" ( ")).replace(QLatin1Char(')'), QStringLiteral(" ) "));
	const QStringList tokens = value.split(QRegularExpression(QStringLiteral(R"(\s+)")), Qt::SkipEmptyParts);
	bool ok = false;
	const int count = tokens.value(0).toInt(&ok);
	if (!ok || count <= 0 || tokens.value(1) != QStringLiteral("(")) {
		curve.truncated = true;
		return curve;
	}
	constexpr int kMaxPoints = 4096;
	int index = 2;
	for (int point = 0; point < std::min(count, kMaxPoints); ++point) {
		LevelMapVec3 local {0.0, 0.0, 0.0, true};
		double* fields[] = {&local.x, &local.y, &local.z};
		bool whole = true;
		for (double* field : fields) {
			bool number = false;
			*field = tokens.value(index++).toDouble(&number);
			whole = whole && number && std::isfinite(*field);
		}
		if (!whole) {
			curve.truncated = true;
			break;
		}
		curve.controlPoints.push_back({origin.x + local.x, origin.y + local.y, origin.z + local.z, true});
	}
	curve.truncated = curve.truncated || curve.controlPoints.size() < count;
	curve.valid = curve.controlPoints.size() >= 2;
	if (!curve.valid) {
		return curve;
	}
	// A Catmull-Rom spline passes through its points; with its ends clamped,
	// the first and last segments use the end point twice. Other kinds are
	// drawn along their control polygon.
	if (curve.type.compare(QStringLiteral("CatmullRomSpline"), Qt::CaseInsensitive) != 0) {
		curve.samples = curve.controlPoints;
		return curve;
	}
	const QVector<LevelMapVec3>& p = curve.controlPoints;
	const qsizetype last = p.size() - 1;
	constexpr int kSteps = 8;
	for (qsizetype segment = 0; segment < last; ++segment) {
		const LevelMapVec3& p0 = p.at(std::max<qsizetype>(segment - 1, 0));
		const LevelMapVec3& p1 = p.at(segment);
		const LevelMapVec3& p2 = p.at(segment + 1);
		const LevelMapVec3& p3 = p.at(std::min<qsizetype>(segment + 2, last));
		for (int step = 0; step < kSteps; ++step) {
			const double t = static_cast<double>(step) / kSteps;
			const double t2 = t * t;
			const double t3 = t2 * t;
			const auto blend = [&](double a, double b, double c, double d) {
				return 0.5 * ((2.0 * b) + ((-a + c) * t) + (((2.0 * a) - (5.0 * b) + (4.0 * c) - d) * t2) + ((-a + (3.0 * b) - (3.0 * c) + d) * t3));
			};
			curve.samples.push_back({blend(p0.x, p1.x, p2.x, p3.x), blend(p0.y, p1.y, p2.y, p3.y), blend(p0.z, p1.z, p2.z, p3.z), true});
		}
	}
	curve.samples.push_back(p.at(last));
	return curve;
}

bool levelMapIdTech4IsGuiKey(const QString& key)
{
	return key.compare(QStringLiteral("gui"), Qt::CaseInsensitive) == 0 || key.compare(QStringLiteral("gui2"), Qt::CaseInsensitive) == 0
		|| key.compare(QStringLiteral("gui3"), Qt::CaseInsensitive) == 0;
}

namespace {

bool switchKey(const LevelMapEntity& entity, const QString& key)
{
	const LevelMapProperty* property = propertyNamed(entity, key);
	if (!property) {
		return false;
	}
	bool ok = false;
	const int value = property->value.trimmed().toInt(&ok);
	return ok && value != 0;
}

QString vectorText(const LevelMapVec3& value)
{
	const auto number = [](double v) { return QString::number(std::abs(v) < 1e-9 ? 0.0 : v, 'g', 9); };
	return QStringLiteral("%1 %2 %3").arg(number(value.x), number(value.y), number(value.z));
}

bool sameVector(const LevelMapEntity& entity, const QString& key, const LevelMapVec3& value)
{
	LevelMapVec3 current;
	if (!vectorKey(entity, key, &current)) {
		return false;
	}
	return std::abs(current.x - value.x) < 1e-6 && std::abs(current.y - value.y) < 1e-6 && std::abs(current.z - value.z) < 1e-6;
}

} // namespace

LevelMapIdTech4LightSettings levelMapIdTech4LightSettings(const LevelMapEntity& entity)
{
	LevelMapIdTech4LightSettings settings;
	settings.projected = propertyNamed(entity, QStringLiteral("light_target")) || propertyNamed(entity, QStringLiteral("light_right"))
		|| propertyNamed(entity, QStringLiteral("light_up"));
	if (!vectorKey(entity, QStringLiteral("light_radius"), &settings.radius)) {
		if (const LevelMapProperty* light = propertyNamed(entity, QStringLiteral("light"))) {
			bool ok = false;
			const double value = light->value.trimmed().toDouble(&ok);
			if (ok && std::isfinite(value)) {
				settings.radius = {value, value, value, true};
			}
		}
	}
	vectorKey(entity, QStringLiteral("light_center"), &settings.center);
	vectorKey(entity, QStringLiteral("light_target"), &settings.target);
	vectorKey(entity, QStringLiteral("light_right"), &settings.right);
	vectorKey(entity, QStringLiteral("light_up"), &settings.up);
	settings.hasStart = vectorKey(entity, QStringLiteral("light_start"), &settings.start);
	settings.hasEnd = vectorKey(entity, QStringLiteral("light_end"), &settings.end);
	if (const LevelMapProperty* colour = propertyNamed(entity, QStringLiteral("_color"))) {
		settings.colour = colour->value.trimmed();
	}
	if (const LevelMapProperty* material = propertyNamed(entity, QStringLiteral("texture"))) {
		settings.material = material->value.trimmed();
	}
	settings.noShadows = switchKey(entity, QStringLiteral("noshadows"));
	settings.noSpecular = switchKey(entity, QStringLiteral("nospecular"));
	settings.noDiffuse = switchKey(entity, QStringLiteral("nodiffuse"));
	settings.parallel = switchKey(entity, QStringLiteral("parallel"));
	return settings;
}

void levelMapIdTech4LightKeyChanges(const LevelMapEntity& entity, const LevelMapIdTech4LightSettings& settings, QVector<LevelMapProperty>* set,
	QStringList* remove)
{
	QVector<LevelMapProperty> sets;
	QStringList removes;
	const auto setVector = [&](const QString& key, const LevelMapVec3& value) {
		if (!sameVector(entity, key, value)) {
			sets.push_back({key, vectorText(value), 0});
		}
	};
	const auto drop = [&](const QString& key) {
		if (propertyNamed(entity, key)) {
			removes << key;
		}
	};
	const auto setText = [&](const QString& key, const QString& value) {
		const LevelMapProperty* current = propertyNamed(entity, key);
		if (value.isEmpty()) {
			drop(key);
		} else if (!current || current->value.trimmed() != value) {
			sets.push_back({key, value, 0});
		}
	};
	const auto setSwitch = [&](const QString& key, bool on) {
		if (on) {
			if (!switchKey(entity, key)) {
				sets.push_back({key, QStringLiteral("1"), 0});
			}
		} else {
			drop(key);
		}
	};
	if (settings.projected) {
		setVector(QStringLiteral("light_target"), settings.target);
		setVector(QStringLiteral("light_right"), settings.right);
		setVector(QStringLiteral("light_up"), settings.up);
		if (settings.hasStart) {
			setVector(QStringLiteral("light_start"), settings.start);
		} else {
			drop(QStringLiteral("light_start"));
		}
		if (settings.hasEnd) {
			setVector(QStringLiteral("light_end"), settings.end);
		} else {
			drop(QStringLiteral("light_end"));
		}
		drop(QStringLiteral("light_radius"));
		drop(QStringLiteral("light_center"));
		drop(QStringLiteral("light"));
	} else {
		setVector(QStringLiteral("light_radius"), settings.radius);
		// No centre is the light's own origin; the key is written only when moved.
		if (std::abs(settings.center.x) > 1e-9 || std::abs(settings.center.y) > 1e-9 || std::abs(settings.center.z) > 1e-9) {
			setVector(QStringLiteral("light_center"), settings.center);
		} else {
			drop(QStringLiteral("light_center"));
		}
		drop(QStringLiteral("light"));
		for (const QString& key : {QStringLiteral("light_target"), QStringLiteral("light_right"), QStringLiteral("light_up"),
				 QStringLiteral("light_start"), QStringLiteral("light_end")}) {
			drop(key);
		}
	}
	setText(QStringLiteral("_color"), settings.colour.trimmed());
	setText(QStringLiteral("texture"), settings.material.trimmed());
	setSwitch(QStringLiteral("noshadows"), settings.noShadows);
	setSwitch(QStringLiteral("nospecular"), settings.noSpecular);
	setSwitch(QStringLiteral("nodiffuse"), settings.noDiffuse);
	setSwitch(QStringLiteral("parallel"), settings.parallel);
	if (set) {
		*set = sets;
	}
	if (remove) {
		*remove = removes;
	}
}

bool levelMapIdTech4EntityIsLight(const LevelMapEntity& entity)
{
	if (entity.className.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0) {
		return true;
	}
	return propertyNamed(entity, QStringLiteral("light_radius")) || propertyNamed(entity, QStringLiteral("light_target"));
}

LevelMapIdTech4LightVolume levelMapIdTech4LightVolume(const LevelMapEntity& entity)
{
	LevelMapIdTech4LightVolume volume;
	if (!levelMapIdTech4EntityIsLight(entity)) {
		return volume;
	}
	LevelMapVec3 origin;
	if (!vectorKey(entity, QStringLiteral("light_origin"), &origin) && !vectorKey(entity, QStringLiteral("origin"), &origin)) {
		return volume;
	}
	const LevelMapIdTech4Axis axis = lightAxis(entity);
	const LevelMapVec3 r0 = axisRow(axis, 0);
	const LevelMapVec3 r1 = axisRow(axis, 1);
	const LevelMapVec3 r2 = axisRow(axis, 2);
	const auto world = [&](const LevelMapVec3& local) {
		return LevelMapVec3 {origin.x + (local.x * r0.x) + (local.y * r1.x) + (local.z * r2.x),
			origin.y + (local.x * r0.y) + (local.y * r1.y) + (local.z * r2.y), origin.z + (local.x * r0.z) + (local.y * r1.z) + (local.z * r2.z), true};
	};
	volume.origin = origin;
	LevelMapVec3 target;
	LevelMapVec3 right;
	LevelMapVec3 up;
	const bool gotTarget = vectorKey(entity, QStringLiteral("light_target"), &target);
	const bool gotRight = vectorKey(entity, QStringLiteral("light_right"), &right);
	const bool gotUp = vectorKey(entity, QStringLiteral("light_up"), &up);
	if ((gotTarget || gotRight || gotUp) != (gotTarget && gotRight && gotUp)) {
		volume.badTarget = true;
		return volume;
	}
	volume.valid = true;
	if (!gotTarget) {
		LevelMapVec3 center {0.0, 0.0, 0.0, true};
		vectorKey(entity, QStringLiteral("light_center"), &center);
		volume.center = world(center);
		LevelMapVec3 radius;
		if (!vectorKey(entity, QStringLiteral("light_radius"), &radius)) {
			double value = 300.0;
			if (const LevelMapProperty* light = propertyNamed(entity, QStringLiteral("light"))) {
				bool ok = false;
				const double number = light->value.trimmed().toDouble(&ok);
				if (ok && std::isfinite(number)) {
					value = number;
				}
			}
			radius = {value, value, value, true};
		}
		volume.radius = radius;
		const auto corner = [&](int index) {
			return world({(index & 1) ? radius.x : -radius.x, (index & 2) ? radius.y : -radius.y, (index & 4) ? radius.z : -radius.z, true});
		};
		for (int index = 0; index < 8; ++index) {
			for (const int bit : {1, 2, 4}) {
				if ((index & bit) == 0) {
					volume.edges.push_back({corner(index), corner(index | bit)});
				}
			}
		}
		return volume;
	}
	volume.projected = true;
	volume.center = origin;
	LevelMapVec3 end = target;
	vectorKey(entity, QStringLiteral("light_end"), &end);
	LevelMapVec3 start {0.0, 0.0, 0.0, true};
	const bool gotStart = vectorKey(entity, QStringLiteral("light_start"), &start) && dot3(start, start) > 1e-9;
	// The pyramid opens from the origin through ±right and ±up at the target;
	// light_start and light_end clip it along the target direction.
	const double targetLength = dot3(target, target);
	const auto section = [&](const LevelMapVec3& along) {
		const double scale = targetLength > 1e-9 ? dot3(along, target) / targetLength : 1.0;
		std::array<LevelMapVec3, 4> points;
		const double signs[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
		for (int index = 0; index < 4; ++index) {
			const double a = signs[index][0] * scale;
			const double b = signs[index][1] * scale;
			points[static_cast<size_t>(index)] = world({along.x + (a * right.x) + (b * up.x), along.y + (a * right.y) + (b * up.y),
				along.z + (a * right.z) + (b * up.z), true});
		}
		return points;
	};
	const std::array<LevelMapVec3, 4> outer = section(end);
	for (int index = 0; index < 4; ++index) {
		volume.edges.push_back({outer[static_cast<size_t>(index)], outer[static_cast<size_t>((index + 1) % 4)]});
	}
	if (gotStart) {
		const std::array<LevelMapVec3, 4> inner = section(start);
		for (int index = 0; index < 4; ++index) {
			volume.edges.push_back({inner[static_cast<size_t>(index)], inner[static_cast<size_t>((index + 1) % 4)]});
			volume.edges.push_back({inner[static_cast<size_t>(index)], outer[static_cast<size_t>(index)]});
		}
	} else {
		for (int index = 0; index < 4; ++index) {
			volume.edges.push_back({origin, outer[static_cast<size_t>(index)]});
		}
	}
	return volume;
}

bool levelMapEngineHintIsIdTech4(const QString& normalizedHint)
{
	const QString hint = normalizedHint.trimmed().toLower();
	if (hint.contains(QStringLiteral("idtech4")) || hint.contains(QStringLiteral("idtech-4"))) {
		return true;
	}
	static const QStringList names {
		QStringLiteral("doom3"), QStringLiteral("doom-3"), QStringLiteral("doom3-bfg"), QStringLiteral("doom3bfg"),
		QStringLiteral("quake4"), QStringLiteral("quake-4"), QStringLiteral("prey"), QStringLiteral("darkmod"),
		QStringLiteral("dark-mod"), QStringLiteral("the-dark-mod"), QStringLiteral("thedarkmod"), QStringLiteral("tdm"),
	};
	return names.contains(hint);
}

bool levelMapIsIdTech4(const LevelMapDocument& document)
{
	return document.engineFamily.compare(QLatin1String(kLevelMapIdTech4Family), Qt::CaseInsensitive) == 0;
}

QString levelMapAuthoredMaterialName(const LevelMapDocument& document, const QString& name)
{
	const QString trimmed = name.trimmed();
	if (!levelMapIsIdTech4(document)) {
		return trimmed;
	}
	if (trimmed.startsWith(QStringLiteral("common/"), Qt::CaseInsensitive) || trimmed.startsWith(QStringLiteral("editor/"), Qt::CaseInsensitive)) {
		return QStringLiteral("textures/") + trimmed;
	}
	return trimmed;
}

QString levelMapDocumentFormatDisplayName(const LevelMapDocument& document)
{
	if (!levelMapIsIdTech4(document)) {
		return levelMapFormatDisplayName(document.format);
	}
	const double version = levelMapIdTech4Version(document);
	return version > 0.0 ? QCoreApplication::translate("SlopStudioLevelMap", "idTech4 MAP (Version %1)").arg(QString::number(version))
						 : QCoreApplication::translate("SlopStudioLevelMap", "idTech4 MAP");
}

double levelMapIdTech4Version(const LevelMapDocument& document)
{
	bool inBlockComment = false;
	for (const QString& rawLine : document.textLines) {
		QStringView line = QStringView(rawLine).trimmed();
		while (!line.isEmpty()) {
			if (inBlockComment) {
				const qsizetype end = line.indexOf(QStringLiteral("*/"));
				if (end < 0) {
					line = {};
					break;
				}
				inBlockComment = false;
				line = line.mid(end + 2).trimmed();
				continue;
			}
			if (line.startsWith(QStringLiteral("//"))) {
				line = {};
				break;
			}
			if (line.startsWith(QStringLiteral("/*"))) {
				inBlockComment = true;
				line = line.mid(2);
				continue;
			}
			break;
		}
		if (line.isEmpty()) {
			continue;
		}
		// The first real token decides: an entity's brace means no header.
		if (!line.startsWith(QStringLiteral("Version"), Qt::CaseInsensitive)) {
			return 0.0;
		}
		const QStringView rest = line.mid(7).trimmed();
		qsizetype end = 0;
		while (end < rest.size() && !rest.at(end).isSpace() && rest.at(end) != QLatin1Char('{')) {
			++end;
		}
		bool ok = false;
		const double version = rest.left(end).toDouble(&ok);
		return ok && version > 0.0 ? version : 0.0;
	}
	return 0.0;
}

} // namespace slopstudio
