#pragma once
// =============================================================================
// SceneView: the viewport. Shows the GBA screen (240x160, filled with the
// scene's background color) in the middle of a larger canvas, so objects
// outside the screen stay visible and can be dragged back.
//
// Mouse:  left drag = move an object      wheel = zoom (whole steps)
//         middle drag = pan               Hand tool on = left drag pans
// Drop:   Assets sprites create objects at the drop point (sheets are skipped)
// Units:  the QGraphicsScene uses GBA pixels, so item positions are exactly the
//         positions stored in the scene file.
// =============================================================================

#include <QGraphicsView>

#include <map>
#include <string>

class EditorState;
class QGraphicsPixmapItem;
class QGraphicsRectItem;
class QGraphicsSimpleTextItem;
class QMimeData;

class SceneView : public QGraphicsView {
    Q_OBJECT
public:
    explicit SceneView(EditorState* state, QWidget* parent = nullptr);

    int zoom() const { return kZoomSteps[zoomStep_]; }
    void zoomBy(int steps);
    void setSnapToGrid(bool snap);
    void setHandTool(bool on);
    void centerOnScreen();

signals:
    void zoomChanged(int zoom);
    void hoveredPixel(int x, int y);  // GBA coordinates under the mouse

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;

private:
    struct ObjectItems {
        QGraphicsPixmapItem* sprite = nullptr;
        QGraphicsRectItem* marker = nullptr;  // for objects without a sprite
    };
    static constexpr int kZoomSteps[] = {1, 2, 3, 4, 5, 6, 8};

    void sync();
    void applyZoom();
    std::string objectAt(const QPointF& scenePos) const;
    QPoint toGba(const QPointF& viewPos) const;
    // Places convertible sprites from an Assets drag at a view-local position.
    bool placeDroppedAssets(const QMimeData* mime, const QPointF& viewPos);

    EditorState* state_;
    QGraphicsScene* canvas_;
    QGraphicsRectItem* screen_ = nullptr;
    QGraphicsPixmapItem* background_ = nullptr;  // Mode 0 BG0 tilemap preview
    QGraphicsRectItem* selectionBox_ = nullptr;
    QGraphicsRectItem* colliderBox_ = nullptr;  // BoxCollider outline on the selection
    QGraphicsSimpleTextItem* selectionLabel_ = nullptr;
    std::map<std::string, ObjectItems> items_;
    int zoomStep_ = 1;  // 2x: the screen and some room around it fit on a laptop
    bool snap_ = false;
    bool hand_ = false;
    int wheelAccumulated_ = 0;

    // Dragging an object.
    bool dragging_ = false;
    int dragSession_ = 0;
    QPoint dragOffset_;  // mouse position minus object position, at the start
    // Panning with the middle button.
    bool panning_ = false;
    QPoint panLast_;
};
