// LumaInk (原 WGR - Writing Glass Realtime) | 开发者：WGR | GPL-3.0-or-later
#include "EulaDialog.h"

#include <QAbstractAnimation>
#include <QCheckBox>
#include <QEasingCurve>
#include <QHBoxLayout>
#include <QLabel>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QShowEvent>
#include <QTextBrowser>
#include <QVBoxLayout>

void EulaDialog::showEvent(QShowEvent *e) {
    QDialog::showEvent(e);
    // 过渡动画：首次显示时淡入（约 220ms）
    if (m_fadedIn) return;
    m_fadedIn = true;
    setWindowOpacity(0.0);
    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(220);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::OutCubic);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

QString EulaDialog::eulaHtml() {
    return QStringLiteral(R"(<html><body style="font-family:'Microsoft YaHei'; font-size:14px; color:#222;">
<h2 style="margin-bottom:4px;">LumaInk 使用须知</h2>
<p style="color:#666; margin-top:0;">LumaInk（原名 WGR - Writing Glass Realtime）屏幕批注软件 · 版本 1.3 · 开发者：<b>WGR</b></p>

<h3>一、软件性质</h3>
<p>LumaInk 是由开发者 <b>WGR</b> 开发并依 <b>GPL-3.0-or-later</b> 许可证开源的免费软件。您可以自由地使用、复制、修改和再分发本软件，但再分发的衍生作品同样必须以 GPL-3.0 兼容的许可证开源，并保留开发者署名 WGR。完整条款见随附的 LICENSE 文件。</p>

<h3>二、免责声明</h3>
<p>本软件按"现状"提供，不附带任何形式的明示或暗示担保。在法律允许的最大范围内，开发者不对因使用或无法使用本软件而导致的任何直接或间接损失（包括但不限于数据丢失、课堂或会议中断、设备故障、利润损失）承担责任。</p>

<h3>三、使用场景与风险提示</h3>
<p>1. 本软件会在屏幕最顶层叠加一个透明批注层，并在批注模式下截获鼠标输入。此时您将<b>无法操作下层的其他程序</b>，请通过工具栏"鼠标"按钮、Esc 键或快捷键 Ctrl+Alt+D 切回鼠标模式。</p>
<p>2. 请勿在进行网银、密码输入等安全敏感操作时开启批注模式。</p>
<p>3. 在正式授课、演示或投屏前，请先自行测试并熟悉各项功能，避免因操作不熟影响使用。</p>
<p>4. 本软件在 Windows 10 / 11 上开发与测试，其他系统或特殊显示环境（多屏混合缩放、远程桌面等）下的表现不作保证。</p>

<h3>四、隐私说明</h3>
<p>LumaInk <b>不收集、不上传任何个人数据</b>，不包含账号登录、遥测、统计上报或广告。您的画笔颜色、粗细等设置仅保存在本软件所在目录下的 settings.ini 文件中，可随时手动删除。</p>

<h3>五、第三方组件</h3>
<p>本软件基于 Qt 6（LGPL v3）构建。Qt 的相关权利归其作者所有。</p>

<h3>六、授权方式</h3>
<p>许可证：GNU General Public License v3.0 or later（GPL-3.0-or-later）。源代码与许可证全文随软件一并提供。</p>

<p style="color:#666; margin-top:16px;">点击"同意并继续"即表示您已阅读、理解并接受上述全部条款。若不同意，请点击"不同意并退出"，软件将立即结束运行。</p>
</body></html>)");
}

EulaDialog::EulaDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("使用须知 - LumaInk");
    setMinimumSize(700, 580);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 18);
    lay->setSpacing(12);

    auto *title = new QLabel("LumaInk · 使用须知");
    QFont f = title->font();
    f.setPointSize(16);
    f.setBold(true);
    title->setFont(f);
    lay->addWidget(title);

    auto *sub = new QLabel("LumaInk 屏幕批注软件 · 开发者：WGR");
    sub->setStyleSheet("color:#666;");
    lay->addWidget(sub);

    auto *browser = new QTextBrowser;
    browser->setOpenExternalLinks(true);
    browser->setHtml(eulaHtml());
    lay->addWidget(browser, 1);

    m_agreeCheck = new QCheckBox("我已阅读并同意上述全部条款");
    lay->addWidget(m_agreeCheck);

    auto *row = new QHBoxLayout;
    row->addStretch(1);
    auto *btnDisagree = new QPushButton("不同意并退出");
    auto *btnAgree = new QPushButton("同意并继续");
    btnAgree->setDefault(true);
    btnAgree->setEnabled(false);
    btnAgree->setStyleSheet("QPushButton { background:#2F7BFF; color:white; padding:6px 18px; border-radius:6px; }"
                            "QPushButton:disabled { background:#9DB9E8; }"
                            "QPushButton:hover:enabled { background:#2A6DE0; }");
    btnDisagree->setStyleSheet("padding:6px 18px;");
    row->addWidget(btnDisagree);
    row->addWidget(btnAgree);
    lay->addLayout(row);

    m_agreeBtn = btnAgree;
    connect(m_agreeCheck, &QCheckBox::toggled, btnAgree, &QPushButton::setEnabled);
    connect(btnAgree, &QPushButton::clicked, this, &QDialog::accept);
    connect(btnDisagree, &QPushButton::clicked, this, &QDialog::reject);
}
