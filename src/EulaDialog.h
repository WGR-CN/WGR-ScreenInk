#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR
#include <QDialog>

class QCheckBox;
class QPushButton;
class QShowEvent;

// 启动时必须弹出的"使用须知"对话框：不同意则退出程序
class EulaDialog : public QDialog {
    Q_OBJECT
public:
    explicit EulaDialog(QWidget *parent = nullptr);

    // 使用须知正文（HTML），供"关于"对话框复用
    static QString eulaHtml();

protected:
    void showEvent(QShowEvent *e) override;

private:
    QCheckBox *m_agreeCheck = nullptr;
    QPushButton *m_agreeBtn = nullptr;
    bool m_fadedIn = false;
};
