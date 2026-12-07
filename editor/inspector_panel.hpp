#pragma once
// =============================================================================
// InspectorPanel: the selected object's name and components, as editable
// fields. Every change goes through the core Document, so it can be undone.
//
// The fields are only re-created when the selection or the list of components
// changes. Otherwise (for example during a drag in the viewport) just their
// values are updated, so a field the user is typing in keeps its focus.
// =============================================================================

#include <QWidget>

#include <string>
#include <vector>

class EditorState;
class QFormLayout;
class QLabel;
class QLineEdit;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QVBoxLayout;

class InspectorPanel : public QWidget {
    Q_OBJECT
public:
    explicit InspectorPanel(EditorState* state, QWidget* parent = nullptr);

private:
    void refresh();
    void rebuild();
    void updateValues();
    void addScriptFields(QFormLayout* form, const std::string& objectId, const std::string& componentId,
                         const std::string& scriptName);
    int session();  // one undo step per field edit (typing, arrows or wheel)

    EditorState* state_;
    QVBoxLayout* layout_;
    QWidget* content_ = nullptr;
    std::string shape_;  // object ID + component IDs the fields were built for
    int session_ = 0;

    // Fields of the current object (null when it lacks that component).
    QLineEdit* name_ = nullptr;
    QSpinBox* x_ = nullptr;
    QSpinBox* y_ = nullptr;
    QLabel* screenPos_ = nullptr;
    QComboBox* sprite_ = nullptr;
    QSpinBox* frame_ = nullptr;
    QSpinBox* priority_ = nullptr;

    // Value fields of Script components; kept up to date by updateValues().
    enum class ValueKind { Fixed, Int, Bool };
    struct ScriptField {
        QWidget* widget;
        ValueKind kind;
        std::string objectId;
        std::string componentId;
        std::string property;
        std::string defaultText;  // the GBE_PROPERTY default, as written in the script
    };
    std::vector<ScriptField> scriptFields_;
};
