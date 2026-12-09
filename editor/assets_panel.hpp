#pragma once
// =============================================================================
// AssetsPanel: imported sprites in a folder tree under assets/.
// Shift/Ctrl multi-select; drag selection to a folder, the Scene, or the
// Inspector. Filter: All / Sprites / Sheets.
// =============================================================================

#include <QStringList>
#include <QWidget>

class EditorState;
class QComboBox;
class QTreeWidget;
class QTreeWidgetItem;

class AssetsPanel : public QWidget {
    Q_OBJECT
public:
    explicit AssetsPanel(EditorState* state, QWidget* parent = nullptr);

public slots:
    void importDialog();

private:
    enum class Filter { All = 0, Sprites = 1, Sheets = 2 };

    void rebuild();
    void addSelectedToScene();
    void unpackSelected();
    void renameSelected();
    void deleteSelected();
    void moveSelected();
    void moveAssetsToFolder(const QStringList& ids, const QString& folderRel);
    void newFolder();
    void contextMenu(const QPoint& pos);

    QStringList selectedAssetIds() const;
    QString selectedFolderRel() const;  // "" = assets root; else "enemies" etc.
    bool isFolderItem(QTreeWidgetItem* item) const;
    bool isSheetAsset(const std::string& assetId) const;
    Filter currentFilter() const;

    EditorState* state_;
    QTreeWidget* tree_;
    QComboBox* filter_;
    QString shownFingerprint_;  // rebuild only when assets/folders/filter change
};
