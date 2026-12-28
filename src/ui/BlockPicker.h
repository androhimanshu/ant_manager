#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QLabel;
class QLineEdit;
class QListWidget;
class QPainter;
class QRectF;

// Chooses the step to add to a loop: in groups, with a search field, and always
// small enough for the screen.
class BlockPicker : public QDialog
{
    Q_OBJECT
public:
    enum Group { Page, Touch, Wait, Tabs, If, Values, Computer, Flow, GroupCount };
    struct Block {
        const char *kind;  // a type of LoopStep, or a shortcut that LoopsDialog::addStep() knows
        Group group;
        const char *name, *hint;
    };
    static const QList<Block> &blocks();
    static Group groupOf(const QString &type);  // of a step
    static void drawIcon(QPainter *p, const QRectF &box, Group group, const QColor &color);

    explicit BlockPicker(QWidget *parent = nullptr);
    bool choose(const QString &name);  // as if it was clicked. false = it isn't in the list

signals:
    void chosen(const QString &kind);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void fill();
    void accept() override;

    QLineEdit *m_search;
    QListWidget *m_groups, *m_list;
    QLabel *m_none;
};
