#include "panels.h"
#include "ai.h"
#include "appearance.h"
#include "document.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QUrl>
SettingsDialog::SettingsDialog(Settings& s, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Mokou Screenshot · 设置");
    resize(720, 690);
    styleDialog(this);
    auto main = new QVBoxLayout(this);
    main->setContentsMargins(20, 18, 20, 16);
    main->setSpacing(14);
    auto heading = new QLabel("Mokou   /   偏好设置");
    heading->setStyleSheet("font-size:22px;font-weight:600;");
    main->addWidget(heading);
    auto tabs = new QTabWidget;
    tabs->setObjectName("settingsTabs");
    main->addWidget(tabs, 1);
    const auto page = [&](const QString& name) {
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto widget = new QWidget;
        auto form = new QFormLayout(widget);
        form->setContentsMargins(18, 20, 18, 18);
        form->setVerticalSpacing(12);
        form->setHorizontalSpacing(24);
        form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        scroll->setWidget(widget);
        tabs->addTab(scroll, name);
        return form;
    };
    auto general = page("常规与录屏");
    const auto section = [](QFormLayout* form, const QString& title) {
        auto label = new QLabel(title);
        label->setStyleSheet("font-size:15px; font-weight:600; padding:5px 10px; "
                             "background:rgba(76,169,134,28); border-radius:6px;");
        form->addRow(label);
    };
    const auto toggle = [](QFormLayout* form, const QString& title, bool value) {
        auto check = new QCheckBox(title);
        check->setChecked(value);
        form->addRow(check);
        return check;
    };
    const auto number = [general](const QString& label, int min, int max, int value, const QString& suffix) {
        auto spin = new QSpinBox;
        spin->setRange(min, max);
        spin->setValue(value);
        spin->setSuffix(suffix);
        general->addRow(label, spin);
        return spin;
    };
    section(general, "框选与贴图");
    auto snap = toggle(general, "悬停预览窗口范围，单击框选窗口", s.windowSnap);
    snap->setObjectName("windowSnap");
    auto hints = toggle(general, "显示框选操作提示", s.showHints);
    auto shade = number("选区外暗度", 0, 86, qRound(s.shadeOpacity / 2.55), " %");
    auto opacity = number("贴图初始不透明度", 20, 100, s.pinOpacity, " %");
    auto interval = number("滚动截图采样间隔", 250, 2000, s.scrollInterval, " ms");
    interval->setSingleStep(50);
    section(general, "保存与历史");
    struct DirectoryRow {
        QLineEdit* path;
        QCheckBox* follow;
    };
    const auto directory = [&](const QString& name, const QString& id, const QString& custom,
                               QString (*systemPath)()) {
        auto line = new QLineEdit(custom.isEmpty() ? systemPath() : custom);
        line->setObjectName(id);
        auto row = new QHBoxLayout;
        row->addWidget(line, 1);
        auto choose = new QPushButton("选择…");
        row->addWidget(choose);
        auto follow = new QCheckBox("跟随系统");
        follow->setObjectName(id + "Follow");
        follow->setChecked(custom.isEmpty());
        row->addWidget(follow);
        general->addRow(name, row);
        connect(follow, &QCheckBox::clicked, this, [line, systemPath, previous = custom](bool checked) mutable {
            if (checked) {
                previous = line->text();
                line->setText(systemPath());
            } else if (!previous.isEmpty())
                line->setText(previous);
        });
        connect(line, &QLineEdit::textEdited, this, [follow] { follow->setChecked(false); });
        connect(choose, &QPushButton::clicked, this, [this, line, follow] {
            const auto value = QFileDialog::getExistingDirectory(this, "选择保存目录", line->text());
            if (!value.isEmpty()) {
                line->setText(value);
                follow->setChecked(false);
            }
        });
        return DirectoryRow { line, follow };
    };
    auto pictures = directory(
        "截图目录", "imageDirectory", s.customImageDirectory, Settings::defaultImageDirectory);
    auto compression = new QComboBox;
    compression->addItems({ "快速无损", "标准无损" });
    compression->setCurrentIndex(s.pngCompression < 0 ? 1 : 0);
    general->addRow("PNG 压缩", compression);
    auto history = number("最近截图", 0, 100, s.historyLimit, " 张");
    history->setSpecialValueText("不保留历史记录");
    history->setObjectName("historyLimit");
    auto note = new QLabel("左键点击托盘查看历史。只记录已保存文件的路径，设为 0 会清空记录，保留原图。");
    note->setWordWrap(true);
    general->addRow(note);
    auto notify = toggle(general, "截图保存后显示通知", s.notifySave);
    section(general, "录屏与快捷键");
    auto videos = directory(
        "录屏目录", "videoDirectory", s.customVideoDirectory, Settings::defaultVideoDirectory);
    auto format = new QComboBox;
    format->addItems({ "MP4", "WebM" });
    format->setCurrentIndex(s.videoFormat == "webm" ? 1 : 0);
    general->addRow("录屏格式", format);
    auto fps = new QSpinBox;
    fps->setRange(5, 60);
    fps->setValue(s.frameRate);
    fps->setSuffix(" fps");
    general->addRow("录屏帧率", fps);
    auto shortcutNote = new QLabel("默认使用 PrtScn，保留你在 KDE 中设置的快捷键。\n录屏时再按"
                                   "截图快捷键即可停止，声音默认关闭。");
    shortcutNote->setWordWrap(true);
    general->addRow(shortcutNote);
    auto kcm = new QPushButton("打开 KDE 快捷键设置");
    general->addRow(kcm);
    connect(kcm, &QPushButton::clicked, this,
        [] { QDesktopServices::openUrl(QUrl("systemsettings://kcm_keys")); });
    auto recognition = page("OCR");
    section(recognition, "文字识别与复制");
    auto backend = new QComboBox;
    backend->setObjectName("ocrBackend");
    backend->addItems({ "RapidOCR（本地）", "视觉 AI（API）" });
    backend->setCurrentIndex(s.localOcr ? 0 : 1);
    recognition->addRow("OCR 后端", backend);
    auto language = new QComboBox;
    language->setObjectName("rapidLanguage");
    language->addItem("中文／英文／日文混合", "multi");
    language->addItem("法语", "french");
    language->addItem("韩语", "korean");
    language->addItem("俄语", "russian");
    language->setCurrentIndex(qMax(0, language->findData(s.rapidLanguage)));
    recognition->addRow("RapidOCR 语言", language);
    language->setEnabled(s.localOcr);
    connect(backend, &QComboBox::currentIndexChanged, language,
        [language](int n) { language->setEnabled(n == 0); });
    auto merge = toggle(recognition, "复制时自动合并段落内的换行，可在工具栏随时切换", s.mergeParagraphs);
    auto ocrNote = new QLabel("RapidOCR 在本机识别，不发送图片，模型在安装时准备。视觉 AI 使用 AI 页 API "
                              "的视觉模型。\n无法定位的文字显示在选区旁，仍可跨段选择、复制。");
    ocrNote->setWordWrap(true);
    recognition->addRow(ocrNote);
    auto qrNote = new QLabel("二维码始终在本机解码，需要本地 OCR 运行环境。不会自动访问链接。");
    qrNote->setWordWrap(true);
    recognition->addRow(qrNote);
    auto apiPage = page("AI");
    auto nested = new QTabWidget;
    nested->setObjectName("aiTabs");
    apiPage->addRow(nested);
    auto connection = new QWidget;
    auto connectionForm = new QFormLayout(connection);
    connectionForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    nested->addTab(connection, "连接");
    auto base = new QLineEdit(s.api.baseUrl);
    base->setObjectName("baseUrl");
    base->setPlaceholderText("http://127.0.0.1:8000/v1");
    connectionForm->addRow("API Base URL", base);
    auto model = new QLineEdit(s.api.model);
    connectionForm->addRow("视觉模型", model);
    auto translator = new QLineEdit(s.api.translationModel);
    translator->setPlaceholderText("留空沿用视觉模型，可填同一 API 下的文本模型");
    connectionForm->addRow("翻译模型", translator);
    auto key = new QLineEdit(s.api.key);
    key->setObjectName("apiKey");
    key->setEchoMode(QLineEdit::Password);
    key->setPlaceholderText("只存本次会话内存");
    connectionForm->addRow("API Key", key);
    auto environment = toggle(connectionForm, "允许使用 MOKOU_API_KEY 环境变量", s.useEnvironmentKey);
    auto warning = new QLabel;
    warning->setWordWrap(true);
    connectionForm->addRow(warning);
    auto updateAddress = [base, key, warning, environment, previous = s.api.baseUrl]() mutable {
        const auto url = AiClient::endpoint(base->text());
        if (AiClient::endpoint(previous) != url) {
            key->clear();
            environment->setChecked(false);
            key->setPlaceholderText("地址已更改，请重新输入 Key 或启用环境变量");
        }
        previous = base->text();
        const bool insecure
            = url.scheme() == "http" && url.host() != "localhost" && !QHostAddress(url.host()).isLoopback();
        warning->setText(insecure ? "此地址使用明文 HTTP，图像、文字和 Key 可能暴露。建议改用 HTTPS。" : "");
        warning->setVisible(insecure);
    };
    updateAddress();
    connect(base, &QLineEdit::textChanged, this, updateAddress);
    connect(environment, &QCheckBox::toggled, this, [key](bool checked) {
        if (checked && key->text().isEmpty())
            key->setText(qEnvironmentVariable("MOKOU_API_KEY"));
        if (!checked && key->text() == qEnvironmentVariable("MOKOU_API_KEY"))
            key->clear();
    });
    auto target = new QLineEdit(s.targetLanguage);
    connectionForm->addRow("译文／回答语言", target);
    auto apiNote = new QLabel(
        "翻译发送 OCR 文字。使用视觉 OCR 且尚无文字时，图像翻译会先发送选区图片。识图也会发送选区图片。Key "
        "不写普通配置。提示词会保存，请勿在提示词中填写 Key。");
    apiNote->setWordWrap(true);
    connectionForm->addRow(apiNote);
    auto prompts = new QWidget;
    auto promptLayout = new QVBoxLayout(prompts);
    nested->addTab(prompts, "提示词");
    auto promptNote = new QLabel("自定义系统提示词会作为 system 消息发送；任务提示词用于各自功能。程序仍附加 "
                                 "JSON、文字 ID 和坐标协议要求。留空系统提示词时不发送 system 消息。");
    promptNote->setWordWrap(true);
    promptLayout->addWidget(promptNote);
    auto promptTabs = new QTabWidget;
    promptLayout->addWidget(promptTabs);
    const auto prompt = [&](const QString& title, const QString& value) {
        auto edit = new QPlainTextEdit(value);
        edit->setMinimumHeight(180);
        promptTabs->addTab(edit, title);
        return edit;
    };
    auto system = prompt("系统", s.api.systemPrompt);
    system->setObjectName("systemPrompt");
    auto ocr = prompt("OCR", s.api.ocrPrompt);
    auto translation = prompt("翻译", s.api.translationPrompt);
    auto describe = prompt("识图", s.api.describePrompt);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setObjectName("apply");
    main->addWidget(buttons);
    buttons->button(QDialogButtonBox::Save)->setText("保存");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=, &s, this] {
        if (!QDir::isAbsolutePath(pictures.path->text()) || !QDir::isAbsolutePath(videos.path->text())) {
            QMessageBox::warning(this, "目录需要绝对路径", "请选择完整的本地目录路径。");
            return;
        }
        if (!base->text().trimmed().isEmpty() && AiClient::endpoint(base->text()).isEmpty()) {
            QMessageBox::warning(
                this, "API 地址无效", "请输入有效 http/https 地址，不包含账号、密码或查询参数。");
            return;
        }
        for (auto edit : { system, ocr, translation, describe })
            if (edit->toPlainText().size() > 16000) {
                QMessageBox::warning(this, "提示词过长", "每个提示词最多 16000 字符。");
                return;
            }
        if (target->text().trimmed().isEmpty()) {
            QMessageBox::warning(this, "请填写语言", "译文／回答语言不能为空。");
            return;
        }
        Settings candidate = s;
        candidate.windowSnap = snap->isChecked();
        candidate.showHints = hints->isChecked();
        candidate.notifySave = notify->isChecked();
        candidate.mergeParagraphs = merge->isChecked();
        candidate.pinOpacity = opacity->value();
        candidate.shadeOpacity = qRound(shade->value() * 2.55);
        candidate.scrollInterval = interval->value();
        candidate.historyLimit = history->value();
        candidate.pngCompression = compression->currentIndex() == 0 ? 20 : -1;
        candidate.useEnvironmentKey = environment->isChecked();
        candidate.customImageDirectory = pictures.follow->isChecked() ? QString() : pictures.path->text();
        candidate.customVideoDirectory = videos.follow->isChecked() ? QString() : videos.path->text();
        candidate.frameRate = fps->value();
        candidate.videoFormat = format->currentIndex() == 1 ? "webm" : "mp4";
        candidate.localOcr = backend->currentIndex() == 0;
        candidate.rapidLanguage = language->currentData().toString();
        candidate.api.baseUrl = base->text().trimmed();
        candidate.api.model = model->text().trimmed();
        candidate.api.translationModel = translator->text().trimmed();
        candidate.api.key = key->text();
        candidate.targetLanguage = target->text().trimmed();
        candidate.api.systemPrompt = system->toPlainText();
        candidate.api.ocrPrompt = ocr->toPlainText();
        candidate.api.translationPrompt = translation->toPlainText();
        candidate.api.describePrompt = describe->toPlainText();
        QString error;
        if (!candidate.save(&error)) {
            QMessageBox::warning(this, "设置未保存", error);
            return;
        }
        s = std::move(candidate);
        accept();
    });
}
CollageDialog::CollageDialog(const QImage& current, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle("Mokou Screenshot · 拼成长图");
    resize(940, 650);
    styleDialog(this);
    auto main = new QVBoxLayout(this);
    main->addWidget(new QLabel("添加图片后拖动列表调整顺序。预览缩放显示，保存时使用原始分辨率。"));
    auto controls = new QHBoxLayout;
    main->addLayout(controls);
    auto add = new QPushButton("添加图片…");
    controls->addWidget(add);
    auto remove = new QPushButton("移除");
    controls->addWidget(remove);
    direction = new QComboBox;
    direction->addItems({ "纵向拼接", "横向拼接" });
    controls->addWidget(direction);
    gap = new QSpinBox;
    gap->setRange(0, 200);
    gap->setSuffix(" px 间距");
    controls->addWidget(gap);
    controls->addStretch();
    auto body = new QHBoxLayout;
    main->addLayout(body, 1);
    list = new QListWidget;
    list->setMaximumWidth(240);
    list->setDragDropMode(QAbstractItemView::InternalMove);
    body->addWidget(list);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    scroll->setWidget(preview);
    body->addWidget(scroll, 1);
    auto addImage = [this](const QString& label, const QImage& image) {
        auto item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, image);
        item->setIcon(QPixmap::fromImage(image.scaled(80, 60, Qt::KeepAspectRatio)));
    };
    if (!current.isNull())
        addImage("当前截图", current);
    connect(add, &QPushButton::clicked, this, [this, addImage] {
        const auto paths = QFileDialog::getOpenFileNames(this, "添加要拼接的图片",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            "图片 (*.png *.jpg *.jpeg *.webp *.bmp)");
        for (const auto& path : paths) {
            QImage i(path);
            if (!i.isNull())
                addImage(QFileInfo(path).fileName(), i);
            else
                QMessageBox::warning(this, "无法打开图片", path);
        }
        refresh();
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        delete list->takeItem(list->currentRow());
        refresh();
    });
    connect(list->model(), &QAbstractItemModel::rowsMoved, this, [this] { refresh(); });
    connect(direction, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(gap, &QSpinBox::valueChanged, this, [this] { refresh(); });
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Save)->setText("保存长图并复制");
    buttons->button(QDialogButtonBox::Save)->setObjectName("apply");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    main->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, &CollageDialog::saveRequested);
    refresh();
}
std::function<QImage()> CollageDialog::composition() const
{
    QList<QImage> images;
    for (int i = 0; i < list->count(); ++i)
        images << list->item(i)->data(Qt::UserRole).value<QImage>();
    return [images, horizontal = direction->currentIndex() == 1, spacing = gap->value()] {
        return Document::stitch(images, horizontal, spacing);
    };
}
void CollageDialog::refresh()
{
    QList<QImage> images;
    for (int i = 0; i < list->count(); ++i)
        images << list->item(i)->data(Qt::UserRole).value<QImage>();
    const auto image
        = Document::stitch(images, direction->currentIndex() == 1, gap->value(), QSize(620, 480));
    if (image.isNull()) {
        preview->setText("添加图片以预览；拼接结果过大时请减少图片。");
        return;
    }
    preview->setPixmap(QPixmap::fromImage(image));
}
