#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR
// UI-5 重大更新弹窗：独立无边框玻璃卡片，首次打开发行版时显示一次。
// 底部两个选项：
//  - 忽略本次：仅关闭，不写配置，下次启动继续弹出；
//  - 不再提示：由 MainWindow 写入 ui/majorUpdateDismissed=true，永不再弹。
#include <QWidget>

class QQuickWidget;
class QShowEvent;
class QKeyEvent;

class MajorUpdateDialog : public QWidget {
    Q_OBJECT
public:
    explicit MajorUpdateDialog(bool dark, QWidget *parent = nullptr);
    ~MajorUpdateDialog() override;

    void setDarkTheme(bool dark);
    bool isDark() const { return m_dark; }

signals:
    void ignoreRequested();
    void neverRemindRequested();

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    QQuickWidget *m_view = nullptr;
    bool m_dark = true;
};