#include "scene_view.hpp"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QGraphicsPixmapItem>
#include <QMimeData>
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <set>

#include "asset_drag.hpp"
#include "editor_state.hpp"

using gbe::editor::Point;

namespace {
constexpr int kScreenW = 240, kScreenH = 160;
// One screen width/height of extra room on every side of the GBA screen.
const QRectF kCanvas(-kScreenW, -kScreenH, kScreenW * 3, kScreenH * 3);
constexpr int kGrid = 8;  // the GBA's tile size
constexpr int kObjectIdKey = 0;  // QGraphicsItem::data() slot holding the object ID

QColor parseHexColor(const std::string& hex) {
    QColor color(QString::fromStdString(hex));
    return color.isValid() ? color : QColor(Qt::black);
}

// GBA colors have 5 bits per channel: show the backdrop the way the GBA will.
QColor toGbaColor(QColor c) {
    auto level = [](int v) { return ((v >> 3) << 3) | ((v >> 3) >> 2); };
    return QColor(level(c.red()), level(c.green()), level(c.blue()));
}
}  // namespace

SceneView::SceneView(EditorState* state, QWidget* parent)
    : QGraphicsView(parent), state_(state), canvas_(new QGraphicsScene(this)) {
    setScene(canvas_);
    canvas_->setSceneRect(kCanvas);
    setBackgroundBrush(QColor(40, 40, 46));
    setTransformationAnchor(AnchorUnderMouse);  // zoom towards the mouse
    setMouseTracking(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    // QGraphicsView delivers some drops to the viewport child; filter those too.
    viewport()->installEventFilter(this);

    // Outside the GBA screen: a slightly lighter area marks the whole canvas.
    canvas_->addRect(kCanvas, Qt::NoPen, QColor(52, 52, 60))->setZValue(-3000);
    screen_ = canvas_->addRect(0, 0, kScreenW, kScreenH, Qt::NoPen, Qt::black);
    screen_->setZValue(-2000);
    // Tilemap sits just above the backdrop color; sprites sit above this.
    background_ = canvas_->addPixmap({});
    background_->setTransformationMode(Qt::FastTransformation);
    background_->setZValue(-1900);
    background_->setVisible(false);
    // Yellow frame in front of everything. A "cosmetic" pen stays 1 screen
    // pixel wide at every zoom level.
    QPen framePen(QColor(255, 220, 80), 1);
    framePen.setCosmetic(true);
    canvas_->addRect(-0.5, -0.5, kScreenW + 1, kScreenH + 1, framePen)->setZValue(2000);
    auto* label = canvas_->addSimpleText("GBA screen 240 x 160");
    label->setBrush(QColor(255, 220, 80));
    label->setFlag(QGraphicsItem::ItemIgnoresTransformations);  // text keeps its size when zooming
    label->setPos(0, kScreenH + 2);

    QPen selectionPen(QColor(80, 200, 255), 2);
    selectionPen.setCosmetic(true);
    selectionBox_ = canvas_->addRect(0, 0, 1, 1, selectionPen);
    selectionBox_->setZValue(1999);
    QPen colliderPen(QColor(80, 220, 120), 1, Qt::DashLine);
    colliderPen.setCosmetic(true);
    colliderBox_ = canvas_->addRect(0, 0, 1, 1, colliderPen, Qt::NoBrush);
    colliderBox_->setZValue(1998);
    colliderBox_->setVisible(false);
    selectionLabel_ = canvas_->addSimpleText("");
    selectionLabel_->setBrush(QColor(80, 200, 255));
    selectionLabel_->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    selectionLabel_->setZValue(1999);

    applyZoom();
    connect(state_, &EditorState::documentChanged, this, &SceneView::sync);
    connect(state_, &EditorState::selectionChanged, this, &SceneView::sync);
    // Centered once the window has its final size (right after it is shown).
    connect(state_, &EditorState::projectOpened, this,
            [this] { QTimer::singleShot(0, this, &SceneView::centerOnScreen); });
}

void SceneView::centerOnScreen() { centerOn(kScreenW / 2.0, kScreenH / 2.0); }

void SceneView::zoomBy(int steps) {
    const int count = static_cast<int>(std::size(kZoomSteps));
    const int next = std::clamp(zoomStep_ + steps, 0, count - 1);
    if (next == zoomStep_) return;
    zoomStep_ = next;
    applyZoom();
}

void SceneView::applyZoom() {
    // Qt measures in logical pixels, so 3x on a 150% display would be 4.5 real
    // pixels per GBA pixel and the pixels would look uneven. Round to a whole
    // number of real screen pixels so every GBA pixel has the same size.
    const double ratio = devicePixelRatioF();
    const double physical = std::max(1.0, std::round(zoom() * ratio));
    setTransform(QTransform::fromScale(physical / ratio, physical / ratio));
    emit zoomChanged(zoom());
}

void SceneView::setSnapToGrid(bool snap) {
    snap_ = snap;
    viewport()->update();
}

void SceneView::setHandTool(bool on) {
    hand_ = on;
    setDragMode(on ? ScrollHandDrag : NoDrag);
}

void SceneView::sync() {
    if (!state_->hasDocument()) return;
    const auto& doc = state_->document();
    const auto& scene = doc.scene();
    screen_->setBrush(toGbaColor(parseHexColor(scene.backgroundColor)));

    // Background tilemap (Mode 0 BG0): drawn on top of the backdrop color so
    // palette index 0 stays transparent the way the GBA does it.
    if (scene.backgroundTilemap) {
        QPixmap tilemap = state_->pixmapForTilemap(*scene.backgroundTilemap);
        background_->setPixmap(tilemap);
        background_->setVisible(!tilemap.isNull());
    } else {
        background_->setPixmap({});
        background_->setVisible(false);
    }

    // 1. Remove items of objects that no longer exist.
    std::set<std::string> alive;
    for (const auto& o : scene.objects) alive.insert(o.id);
    for (auto it = items_.begin(); it != items_.end();) {
        if (!alive.count(it->first)) {
            delete it->second.sprite;
            delete it->second.marker;
            it = items_.erase(it);
        } else {
            ++it;
        }
    }

    // 2. Create or update one item per object.
    for (size_t index = 0; index < scene.objects.size(); ++index) {
        const auto& object = scene.objects[index];
        ObjectItems& items = items_[object.id];
        if (!items.sprite) {
            items.sprite = canvas_->addPixmap({});
            items.sprite->setTransformationMode(Qt::FastTransformation);  // crisp pixels when zoomed
            QPen pen(QColor(200, 200, 220), 1);
            pen.setCosmetic(true);
            items.marker = canvas_->addRect(0, 0, kGrid, kGrid, pen, QColor(200, 200, 220, 60));
            items.sprite->setData(kObjectIdKey, QString::fromStdString(object.id));
            items.marker->setData(kObjectIdKey, QString::fromStdString(object.id));
        }
        const std::string sprite = gbe::editor::spriteOf(object);
        QPixmap pixmap =
            sprite.empty() ? QPixmap() : state_->pixmapFor(sprite, gbe::editor::frameOf(object));
        items.sprite->setPixmap(pixmap);
        items.sprite->setVisible(!pixmap.isNull());
        items.marker->setVisible(pixmap.isNull());
        Point p = gbe::editor::worldPosition(scene, object);
        // On the GBA, the sprite with the LOWER entry number is drawn on top, and
        // entries are given out in hierarchy order. So earlier objects go on top.
        const double z = -static_cast<double>(index);
        for (QGraphicsItem* item : {static_cast<QGraphicsItem*>(items.sprite), static_cast<QGraphicsItem*>(items.marker)}) {
            item->setPos(p.x, p.y);
            item->setZValue(z);
        }
    }

    // 3. Selection frame, BoxCollider outline, and name.
    const auto* selected = gbe::editor::findObject(scene, state_->selected());
    selectionBox_->setVisible(selected != nullptr);
    selectionLabel_->setVisible(selected != nullptr);
    colliderBox_->setVisible(false);
    if (selected) {
        const ObjectItems& items = items_[selected->id];
        QRectF box = items.sprite->isVisible() ? items.sprite->sceneBoundingRect() : items.marker->sceneBoundingRect();
        selectionBox_->setRect(box.adjusted(-0.5, -0.5, 0.5, 0.5));
        selectionLabel_->setText(QString::fromStdString(selected->name));
        selectionLabel_->setPos(box.left(), box.top() - 7);
        if (const auto* collider = gbe::editor::findComponent(*selected, "BoxCollider")) {
            auto size = collider->fields.find("size");
            if (size != collider->fields.end() && size->is_array() && size->size() == 2 &&
                (*size)[0].is_number_integer() && (*size)[1].is_number_integer()) {
                int ox = 0;
                int oy = 0;
                auto offset = collider->fields.find("offset");
                if (offset != collider->fields.end() && offset->is_array() && offset->size() == 2 &&
                    (*offset)[0].is_number_integer() && (*offset)[1].is_number_integer()) {
                    ox = (*offset)[0].get<int>();
                    oy = (*offset)[1].get<int>();
                }
                Point p = gbe::editor::worldPosition(scene, *selected);
                colliderBox_->setRect(p.x + ox, p.y + oy, (*size)[0].get<int>(), (*size)[1].get<int>());
                colliderBox_->setVisible(true);
            }
        }
    }
}

QPoint SceneView::toGba(const QPointF& viewPos) const {
    QPointF p = mapToScene(viewPos.toPoint());
    return {static_cast<int>(std::floor(p.x())), static_cast<int>(std::floor(p.y()))};
}

std::string SceneView::objectAt(const QPointF& scenePos) const {
    // items() returns the topmost item first. Sprites are hit only on visible
    // (non-transparent) pixels, like the player would see them.
    for (QGraphicsItem* item : canvas_->items(scenePos)) {
        QVariant id = item->data(kObjectIdKey);
        if (!id.isValid() || !item->isVisible()) continue;
        if (auto* pixmapItem = qgraphicsitem_cast<QGraphicsPixmapItem*>(item)) {
            QPointF local = pixmapItem->mapFromScene(scenePos);
            QImage image = pixmapItem->pixmap().toImage();
            QPoint pixel(static_cast<int>(std::floor(local.x())), static_cast<int>(std::floor(local.y())));
            if (!image.valid(pixel) || qAlpha(image.pixel(pixel)) == 0) continue;
        }
        return id.toString().toStdString();
    }
    return {};
}

void SceneView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        panning_ = true;
        panLast_ = event->position().toPoint();
        viewport()->setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (hand_ || event->button() != Qt::LeftButton || !state_->hasDocument()) {
        return QGraphicsView::mousePressEvent(event);
    }
    const std::string hit = objectAt(mapToScene(event->position().toPoint()));
    state_->select(hit);
    const auto* object = gbe::editor::findObject(state_->document().scene(), hit);
    if (object && gbe::editor::localPosition(*object)) {
        Point p = gbe::editor::worldPosition(state_->document().scene(), *object);
        dragging_ = true;
        dragSession_ = state_->document().newSession();  // the whole drag = one undo step
        dragOffset_ = toGba(event->position()) - QPoint(p.x, p.y);
    }
}

void SceneView::mouseMoveEvent(QMouseEvent* event) {
    QPoint gba = toGba(event->position());
    emit hoveredPixel(gba.x(), gba.y());
    if (panning_) {
        QPoint now = event->position().toPoint();
        QPoint delta = now - panLast_;
        panLast_ = now;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
        return;
    }
    if (!dragging_) return QGraphicsView::mouseMoveEvent(event);
    QPoint target = gba - dragOffset_;
    if (snap_) {
        auto snap = [](int v) { return static_cast<int>(std::lround(v / static_cast<double>(kGrid))) * kGrid; };
        target = QPoint(snap(target.x()), snap(target.y()));
    }
    const std::string id = state_->selected();
    const int session = dragSession_;
    state_->apply([&](gbe::editor::Document& doc, gbe::Diagnostics&) {
        return doc.moveObject(id, {target.x(), target.y()}, session);
    });
}

void SceneView::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        panning_ = false;
        viewport()->unsetCursor();
        return;
    }
    dragging_ = false;
    QGraphicsView::mouseReleaseEvent(event);
}

void SceneView::wheelEvent(QWheelEvent* event) {
    // One wheel notch (120 units) = one zoom step. Touchpads send smaller
    // amounts, so they are added up until they make a whole notch.
    wheelAccumulated_ += event->angleDelta().y();
    int steps = wheelAccumulated_ / 120;
    wheelAccumulated_ -= steps * 120;
    if (steps != 0) zoomBy(steps);
    event->accept();
}

void SceneView::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument()) {
        event->acceptProposedAction();
        return;
    }
    QGraphicsView::dragEnterEvent(event);
}

void SceneView::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument()) {
        event->acceptProposedAction();
        return;
    }
    QGraphicsView::dragMoveEvent(event);
}

bool SceneView::placeDroppedAssets(const QMimeData* mime, const QPointF& viewPos) {
    const QStringList ids = gbeAssetIdsFrom(mime);
    if (ids.isEmpty() || !state_->hasDocument()) return false;
    const QPoint gba = toGba(viewPos);
    std::string lastId;
    int placed = 0;
    for (const QString& idText : ids) {
        const std::string assetId = idText.toStdString();
        const auto* asset = state_->document().project().findAsset(assetId);
        const auto* sprite = state_->document().sprite(assetId);
        if (!asset || !sprite) continue;
        const int x = gba.x() - sprite->width / 2 + (placed % 4) * 8;
        const int y = gba.y() - sprite->height / 2 + (placed / 4) * 8;
        state_->apply([&](gbe::editor::Document& doc, gbe::Diagnostics& diags) {
            lastId = doc.createObject(doc.uniqueObjectName(gbe::editor::Document::assetName(*asset)), x, y);
            return doc.addComponent(lastId, "SpriteRenderer", assetId, diags) || !lastId.empty();
        });
        ++placed;
    }
    if (placed == 0) {
        state_->log(LogLevel::Error, "Dropped sheets only — Unpack or set frame size first");
        return false;
    }
    if (!lastId.empty()) state_->select(lastId);
    if (placed > 1) state_->log(LogLevel::Info, QString("Added %1 sprites to the scene").arg(placed));
    return true;
}

void SceneView::dropEvent(QDropEvent* event) {
    // Event may arrive on the view; map into viewport space for toGba.
    const QPoint viewPos = viewport()->mapFrom(this, event->position().toPoint());
    if (placeDroppedAssets(event->mimeData(), viewPos)) event->acceptProposedAction();
    else event->ignore();
}

bool SceneView::eventFilter(QObject* watched, QEvent* event) {
    if (watched == viewport()) {
        switch (event->type()) {
            case QEvent::DragEnter:
                if (auto* e = static_cast<QDragEnterEvent*>(event);
                    e->mimeData() && e->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument()) {
                    e->acceptProposedAction();
                    return true;
                }
                break;
            case QEvent::DragMove:
                if (auto* e = static_cast<QDragMoveEvent*>(event);
                    e->mimeData() && e->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument()) {
                    e->acceptProposedAction();
                    return true;
                }
                break;
            case QEvent::Drop: {
                auto* e = static_cast<QDropEvent*>(event);
                if (placeDroppedAssets(e->mimeData(), e->position())) e->acceptProposedAction();
                else e->ignore();
                return true;
            }
            default:
                break;
        }
    }
    return QGraphicsView::eventFilter(watched, event);
}

void SceneView::drawForeground(QPainter* painter, const QRectF& rect) {
    if (!snap_) return;
    // The 8x8 grid (the GBA's tile size), over the whole canvas.
    QPen pen(QColor(255, 255, 255, 28), 0);  // width 0 = always 1 screen pixel
    painter->setPen(pen);
    const QRectF area = rect.intersected(kCanvas);
    const int left = static_cast<int>(std::floor(area.left() / kGrid)) * kGrid;
    const int top = static_cast<int>(std::floor(area.top() / kGrid)) * kGrid;
    for (int x = left; x <= area.right(); x += kGrid) painter->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
    for (int y = top; y <= area.bottom(); y += kGrid) painter->drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
}
