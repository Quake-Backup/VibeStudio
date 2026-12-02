#include "app/level_object_model.h"
#include "app/level_entity_property_delegate.h"
#include "app/studio_icons.h"
#include "core/level_idtech4.h"
#include "app/studio_theme.h"
#include <QCoreApplication>
#include <algorithm>

namespace slopstudio {
namespace {
quint64 referenceKey(LevelMapSelectionRef ref)
{
	return (quint64(ref.kind) << 32) | quint32(ref.objectId);
}
QString singleLine(QString text)
{
	text.replace(QLatin1Char('\n'), QLatin1Char(' '));
	text.replace(QLatin1Char('\r'), QLatin1Char(' '));
	text.replace(QChar::LineSeparator, QLatin1Char(' '));
	text.replace(QChar::ParagraphSeparator, QLatin1Char(' '));
	return text;
}
} // namespace

QString LevelObjectRows::selector(int row) const
{
	return row >= 0 && row < rows.size() ? levelMapSelectionRefId(rows[row].reference) : QString();
}

QPair<QString, QString> LevelObjectRows::text(int row) const
{
	if (row < 0 || row >= rows.size()) { return {}; }
	const auto& entry = rows[row];
	const int id = entry.reference.objectId, at = entry.sourceIndex;
	// Retain the existing translation context when moving labels out of the shell.
	switch (entry.reference.kind) {
	case LevelMapSelectionKind::Entity: {
		const auto& entity = document.entities[at];
		// The world and brush entities have no origin of their own to show.
		const int keys = static_cast<int>(entity.properties.size());
		QString detail = entity.origin.valid
			? QCoreApplication::translate("slopstudio::ApplicationShell", "Origin %1 / %n key(s)", nullptr, keys)
				  .arg(QStringLiteral("%1,%2,%3").arg(entity.origin.x, 0, 'f', 0).arg(entity.origin.y, 0, 'f', 0).arg(entity.origin.z, 0, 'f', 0))
			: QCoreApplication::translate("slopstudio::ApplicationShell", "%n key(s)", nullptr, keys);
		// idTech4 names every entity with `name` and fires with target<N>.
		const bool idTech4 = levelMapIsIdTech4(document);
		for (const auto& property : entity.properties) {
			if (property.value.isEmpty()) { continue; }
			if (idTech4) {
				if (property.key.compare(QLatin1String(kLevelMapIdTech4NameKey), Qt::CaseInsensitive) == 0) {
					detail += QCoreApplication::translate("slopstudio::ApplicationShell", " · named %1").arg(property.value);
				} else if (levelMapIdTech4LinkKind(property.key) == QLatin1String("target")) {
					detail += QCoreApplication::translate("slopstudio::ApplicationShell", " · fires %1").arg(property.value);
				} else if (levelMapIdTech4LinkKind(property.key) == QLatin1String("bind")) {
					detail += QCoreApplication::translate("slopstudio::ApplicationShell", " · bound to %1").arg(property.value);
				}
				continue;
			}
			if (property.key.compare(QStringLiteral("targetname"), Qt::CaseInsensitive) == 0) {
				detail += QCoreApplication::translate("slopstudio::ApplicationShell", " · named %1").arg(property.value);
			} else if (property.key.compare(QStringLiteral("target"), Qt::CaseInsensitive) == 0) {
				detail += QCoreApplication::translate("slopstudio::ApplicationShell", " · fires %1").arg(property.value);
			}
		}
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Entity %1: %2").arg(id).arg(entity.className), detail};
	}
	case LevelMapSelectionKind::QuakeBrush: {
		const auto& brush = document.brushes[at];
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Brush %1").arg(id),
			QCoreApplication::translate("slopstudio::ApplicationShell", "Entity %1 / %2 faces").arg(brush.entityId).arg(brush.faceCount)};
	}
	case LevelMapSelectionKind::QuakePatch: {
		const auto& patch = document.patches[at];
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Patch %1").arg(id),
			QCoreApplication::translate("slopstudio::ApplicationShell", "Entity %1 / %2 by %3 / %4")
				.arg(patch.entityId).arg(patch.width).arg(patch.height).arg(patch.textureName)};
	}
	case LevelMapSelectionKind::DoomVertex: {
		const auto& vertex = document.doomVertices[at];
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Vertex %1").arg(id),
			QCoreApplication::translate("slopstudio::ApplicationShell", "%1, %2").arg(vertex.x, 0, 'f', 0).arg(vertex.y, 0, 'f', 0)};
	}
	case LevelMapSelectionKind::DoomLinedef: {
		const auto& line = document.doomLinedefs[at];
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Linedef %1").arg(id),
			QCoreApplication::translate("slopstudio::ApplicationShell", "%1 > %2 / tag %3")
				.arg(line.startVertex).arg(line.endVertex).arg(line.tag)};
	}
	case LevelMapSelectionKind::DoomSector: {
		const auto& sector = document.doomSectors[at];
		return {QCoreApplication::translate("slopstudio::ApplicationShell", "Sector %1").arg(id),
			QCoreApplication::translate("slopstudio::ApplicationShell", "Floor %1 / ceiling %2 / tag %3")
				.arg(sector.floorHeight).arg(sector.ceilingHeight).arg(sector.tag)};
	}
	case LevelMapSelectionKind::DoomThing: {
		const auto& thing = document.doomThings[at];
		QString thingName = doomThingMeta.value(thing.type).first;
		if (thingName.isEmpty()) {
			for (const LevelMapDoomThingType& dt : levelMapDoomThingTypes(document.doomFormat)) {
				if (dt.type == thing.type) {
					thingName = dt.name;
					break;
				}
			}
		}
		const QString title = thingName.isEmpty()
			? QCoreApplication::translate("slopstudio::ApplicationShell", "Thing %1").arg(id)
			: QCoreApplication::translate("slopstudio::ApplicationShell", "Thing %1: %2").arg(id).arg(thingName);
		return {title,
			QCoreApplication::translate("slopstudio::ApplicationShell", "Type %1 at %2, %3")
				.arg(thing.type).arg(thing.x, 0, 'f', 0).arg(thing.y, 0, 'f', 0)};
	}
	default: return {};
	}
}

QString LevelObjectRows::description(int row) const
{
	const auto [label, detail] = text(row);
	return row >= 0 && row < hidden.size() && hidden.testBit(row)
		? QCoreApplication::translate("slopstudio::ApplicationShell", "%1\n%2 · hidden").arg(label, detail)
		: QStringLiteral("%1\n%2").arg(label, detail);
}

LevelObjectModel::LevelObjectModel(QObject* parent) : QAbstractListModel(parent) {}

void LevelObjectModel::setDocument(const LevelMapDocument& document)
{
	beginResetModel();
	const auto savedColors = m_source.entityColors;
	const auto savedThings = m_source.doomThingMeta;
	m_source = {};
	m_source.document = document;
	m_source.entityColors = savedColors;
	m_source.doomThingMeta = savedThings;
	m_rowsById.clear();
	const auto append = [this](const auto& objects, LevelMapSelectionKind kind) {
		for (int i = 0; i < objects.size(); ++i) {
			const LevelMapSelectionRef ref{kind, objects[i].id};
			m_rowsById.insert(referenceKey(ref), static_cast<int>(m_source.rows.size()));
			m_source.rows.append({ref, i});
		}
	};
	if (document.format != LevelMapFormat::Unknown) {
		if (document.format != LevelMapFormat::DoomWad) { append(document.entities, LevelMapSelectionKind::Entity); }
		append(document.brushes, LevelMapSelectionKind::QuakeBrush);
		append(document.patches, LevelMapSelectionKind::QuakePatch);
		append(document.doomVertices, LevelMapSelectionKind::DoomVertex);
		append(document.doomLinedefs, LevelMapSelectionKind::DoomLinedef);
		append(document.doomSectors, LevelMapSelectionKind::DoomSector);
		append(document.doomThings, LevelMapSelectionKind::DoomThing);
	}
	m_source.hidden.resize(m_source.rows.size());
	endResetModel();
}

void LevelObjectModel::setPresentationMetadata(const QHash<QString, QColor>& entityColors, const QHash<int, QPair<QString, QColor>>& doomThingMeta)
{
	if (m_source.entityColors == entityColors && m_source.doomThingMeta == doomThingMeta) {
		return;
	}
	m_source.entityColors = entityColors;
	m_source.doomThingMeta = doomThingMeta;
	m_swatchCache.clear();
	if (objectCount() > 0) {
		Q_EMIT dataChanged(index(0), index(objectCount() - 1), {Qt::DisplayRole, Qt::DecorationRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
	}
}

bool LevelObjectModel::refreshHidden(const std::function<bool(LevelMapSelectionRef)>& predicate)
{
	QBitArray hidden(objectCount());
	for (int i = 0; i < objectCount(); ++i) { hidden.setBit(i, predicate(m_source.rows[i].reference)); }
	if (hidden == m_source.hidden) { return false; }
	m_source.hidden = std::move(hidden);
	if (objectCount()) { Q_EMIT dataChanged(index(0), index(objectCount() - 1)); }
	return true;
}

int LevelObjectModel::objectCount() const { return static_cast<int>(m_source.rows.size()); }
int LevelObjectModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : std::max(1, objectCount()); }
LevelMapSelectionRef LevelObjectModel::reference(int row) const
{
	return row >= 0 && row < objectCount() ? m_source.rows[row].reference : LevelMapSelectionRef{};
}
int LevelObjectModel::rowForReference(LevelMapSelectionRef reference) const { return m_rowsById.value(referenceKey(reference), -1); }

QVariant LevelObjectModel::data(const QModelIndex& item, int role) const
{
	if (!item.isValid() || item.model() != this || item.column() != 0 || item.row() < 0 || item.row() >= rowCount()) { return {}; }
	if (!objectCount()) {
		if (role != Qt::DisplayRole && role != Qt::AccessibleTextRole && role != Qt::ToolTipRole) { return {}; }
		return m_source.document.format == LevelMapFormat::Unknown
			? QCoreApplication::translate("slopstudio::ApplicationShell", "No level map loaded.")
			: QCoreApplication::translate("slopstudio::ApplicationShell", "No objects parsed from the loaded map.");
	}
	const int row = item.row();
	if (role == Qt::UserRole) { return m_source.selector(row); }
	if (role == Qt::DecorationRole) {
		const auto& entry = m_source.rows[row];
		const auto swatchFor = [this](const QColor& col, bool hollow) -> QIcon {
			if (!col.isValid()) { return {}; }
			const quint64 key = (static_cast<quint64>(col.rgb()) << 1) | (hollow ? 1ull : 0ull);
			QIcon& cached = m_swatchCache[key];
			if (cached.isNull()) {
				cached = makeEntityColorSwatchIcon(col, 1.0, hollow);
			}
			return cached;
		};
		switch (entry.reference.kind) {
		case LevelMapSelectionKind::Entity: {
			const auto& ent = m_source.document.entities[entry.sourceIndex];
			const QColor col = m_source.entityColors.value(ent.className.toLower());
			const bool brush = !ent.origin.valid && ent.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) != 0;
			if (col.isValid()) { return swatchFor(col, brush); }
			return studioIcon(ent.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0 ? QStringLiteral("map") : QStringLiteral("entity"),
				m_source.hidden.testBit(row) ? StudioIconTone::Muted : StudioIconTone::Normal);
		}
		case LevelMapSelectionKind::DoomThing: {
			const auto& thing = m_source.document.doomThings[entry.sourceIndex];
			const QColor col = m_source.doomThingMeta.value(thing.type).second;
			if (col.isValid()) { return swatchFor(col, false); }
			return studioIcon(QStringLiteral("entity"), m_source.hidden.testBit(row) ? StudioIconTone::Muted : StudioIconTone::Normal);
		}
		case LevelMapSelectionKind::QuakeBrush:
			return studioIcon(QStringLiteral("cube"), StudioIconTone::Muted);
		case LevelMapSelectionKind::QuakePatch:
			return studioIcon(QStringLiteral("patch-plane"), StudioIconTone::Muted);
		case LevelMapSelectionKind::DoomSector:
			return studioIcon(QStringLiteral("polygon"), StudioIconTone::Muted);
		case LevelMapSelectionKind::DoomLinedef:
			return studioIcon(QStringLiteral("edge-mode"), StudioIconTone::Muted);
		case LevelMapSelectionKind::DoomVertex:
			return studioIcon(QStringLiteral("vertex-mode"), StudioIconTone::Muted);
		default:
			return {};
		}
	}
	if (role == Qt::ForegroundRole) { return m_source.hidden.testBit(row) ? QVariant(currentStudioTheme().colors.textMuted) : QVariant(); }
	if (role == Qt::AccessibleTextRole || role == Qt::ToolTipRole) { return m_source.description(row); }
	if (role != Qt::DisplayRole && role != Qt::UserRole + 1 && role != Qt::UserRole + 2) { return {}; }
	const auto [label, detail] = m_source.text(row);
	if (role == Qt::UserRole + 1) { return label; }
	if (role == Qt::UserRole + 2) { return detail; }
	// Two elided lines keep layout independent of the number and length of rows.
	// Full author text remains in tooltips, accessibility and the query snapshot.
	return m_source.hidden.testBit(row)
		? QStringLiteral("%1\n%2").arg(singleLine(label), singleLine(QCoreApplication::translate("slopstudio::ApplicationShell", "%1 · hidden").arg(detail)))
		: QStringLiteral("%1\n%2").arg(singleLine(label), singleLine(detail));
}

Qt::ItemFlags LevelObjectModel::flags(const QModelIndex& item) const
{
	return item.isValid() && item.model() == this && item.row() >= 0 && item.row() < objectCount()
		? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags;
}
} // namespace slopstudio
