#include "ui/Pages.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QListWidget>

#include <memory>
#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QStringList>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include "Application.h"
#include "mss/core/Fs.h"
#include "mss/core/Process.h"
#include "mss/library/Organizer.h"
#include "net/DlnaClient.h"
#include "mss/adaptive/AdaptiveEngine.h"
#include "mss/core/Str.h"
#include "mss/Version.h"
#include "mss/core/Time.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "platform/PlatformInfo.h"
#include "ui/Widgets.h"
#include "mss/media/Toolbox.h"
#include <filesystem>
#include <QProgressBar>
#include <QProcess>
#include <QFileInfo>

namespace mss::ui {
namespace {

QLabel* heading(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setFont(Theme::instance().displayFont(24, QFont::Bold));
    label->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().txt)));
    return label;
}

QLabel* muted(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setFont(Theme::instance().uiFont(12));
    label->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    return label;
}

QWidget* row(const QString& label, QWidget* control, QWidget* parent) {
    auto* widget = new QWidget(parent);
    auto* layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 4, 0, 4);
    auto* name = new QLabel(label, widget);
    name->setFont(Theme::instance().uiFont(12));
    name->setMinimumWidth(190);
    layout->addWidget(name);
    layout->addWidget(control, 1);
    return widget;
}

}  // namespace

// ---------------------------------------------------------------- HomePage
HomePage::HomePage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    setObjectName(QStringLiteral("Page"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(28, 22, 28, 28);
    layout->setSpacing(14);

    // hero
    auto* hero = new QFrame(content);
    hero->setObjectName(QStringLiteral("Card"));
    hero->setMinimumHeight(200);
    auto* heroLayout = new QVBoxLayout(hero);
    heroLayout->setContentsMargins(24, 22, 24, 22);

    auto* tag = new QLabel(QStringLiteral("● %1").arg(app_.text("tagline")), hero);
    tag->setFont(Theme::instance().monoFont(9));
    tag->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    heroLayout->addWidget(tag);

    auto* title = new QLabel(QStringLiteral("MSS"), hero);
    title->setFont(Theme::instance().displayFont(52, QFont::Bold));
    title->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().txt)));
    auto* title2 = new QLabel(QStringLiteral("PLAYER"), hero);
    title2->setFont(Theme::instance().displayFont(52, QFont::Bold));
    title2->setStyleSheet(QStringLiteral("color:transparent; -webkit-text-stroke: 1px %1;")
                              .arg(Theme::hex(Theme::instance().colors().amber)));
    heroLayout->addWidget(title);
    heroLayout->addWidget(title2);

    auto* heroText = muted(app_.text("privacyNote"), hero);
    heroText->setWordWrap(true);
    heroLayout->addWidget(heroText);
    heroLayout->addSpacing(8);

    auto* actions = new QHBoxLayout();
    auto* openFile = new Btn(app_.text("openFile"), Btn::Primary, hero);
    openFile->setIconName(QStringLiteral("file"));
    connect(openFile, &QPushButton::clicked, this, &HomePage::openFileRequested);
    auto* openFolder = new Btn(app_.text("openFolder"), Btn::Default, hero);
    openFolder->setIconName(QStringLiteral("folder"));
    connect(openFolder, &QPushButton::clicked, this, &HomePage::openFolderRequested);
    actions->addWidget(openFile);
    actions->addWidget(openFolder);
    actions->addStretch(1);
    heroLayout->addLayout(actions);
    layout->addWidget(hero);

    layout->addWidget(new SectionHead(app_.text("continueWatching"), app_.text("resume")));
    continueRow_ = new QWidget(content);
    auto* continueLayout = new QHBoxLayout(continueRow_);
    continueLayout->setContentsMargins(0, 0, 0, 0);
    continueLayout->setSpacing(10);
    layout->addWidget(continueRow_);

    layout->addWidget(new SectionHead(app_.text("recentlyPlayed")));
    recentRow_ = new QWidget(content);
    auto* recentLayout = new QHBoxLayout(recentRow_);
    recentLayout->setContentsMargins(0, 0, 0, 0);
    recentLayout->setSpacing(10);
    layout->addWidget(recentRow_);

    layout->addWidget(new SectionHead(app_.text("systemProfile"), app_.text("measured")));
    profileBox_ = new QFrame(content);
    profileBox_->setObjectName(QStringLiteral("Card"));
    auto* profileLayout = new QVBoxLayout(profileBox_);
    profileLayout->setContentsMargins(16, 12, 16, 12);
    const auto& hardware = app_.hardware();
    const auto recommendation = adaptive::AdaptiveEngine::recommend(hardware, adaptive::MediaLoad{1920, 1080, 24.0, 8, false, "h264"});
    auto addLine = [&](const QString& key, const QString& value) {
        auto* line = new QLabel(QStringLiteral("%1   %2").arg(key, value), profileBox_);
        line->setFont(Theme::instance().monoFont(10));
        line->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
        profileLayout->addWidget(line);
    };
    addLine(app_.text("cpu"), QStringLiteral("%1 · %2 %3").arg(QString::fromStdString(hardware.cpuName),
                                                             QString::number(hardware.logicalCores), app_.text("cores")));
    addLine(app_.text("memory"), QStringLiteral("%1 MB").arg(hardware.ramMb));
    addLine(app_.text("gpu"), QString::fromStdString(hardware.gpu.name));
    addLine(app_.text("playbackMode"), QString::fromStdString(adaptive::AdaptiveEngine::describe(recommendation)));
    layout->addWidget(profileBox_);
    layout->addStretch(1);

    scroll->setWidget(content);
    root->addWidget(scroll);
    refresh();
}

void HomePage::refresh() {
    if (!continueRow_) return;
    auto clear = [](QWidget* widget) {
        if (!widget) return;
        auto* layout = widget->layout();
        while (QLayoutItem* item = layout->takeAt(0)) {
            if (item->widget()) item->widget()->deleteLater();
            delete item;
        }
    };
    clear(continueRow_);
    clear(recentRow_);

    const auto resumable = app_.repository().continueWatching(8);
    auto* continueLayout = qobject_cast<QHBoxLayout*>(continueRow_->layout());
    if (resumable.empty()) {
        continueLayout->addWidget(muted(app_.text("noneYetSub"), continueRow_));
    } else {
        for (const auto& item : resumable) {
            auto* card = new PosterCard(QString::fromStdString(item.displayTitle()),
                                        QString::fromStdString(str::formatDurationShort(item.duration)),
                                        QString::fromStdString(item.thumb), item.progressPercent(), item.favorite,
                                        continueRow_);
            const int64_t id = item.id;
            connect(card, &PosterCard::activated, this, [this, id] { emit playRequested(id); });
            continueLayout->addWidget(card);
        }
    }
    continueLayout->addStretch(1);

    auto* recentLayout = qobject_cast<QHBoxLayout*>(recentRow_->layout());
    const auto recent = app_.repository().recentlyPlayed(8);
    if (recent.empty()) {
        recentLayout->addWidget(muted(app_.text("noneYet"), recentRow_));
    } else {
        for (const auto& item : recent) {
            auto* card = new PosterCard(QString::fromStdString(item.displayTitle()),
                                        QString::fromStdString(timeutil::formatDate(item.lastPlayed)),
                                        QString::fromStdString(item.thumb), item.progressPercent(), item.favorite,
                                        recentRow_);
            const int64_t id = item.id;
            connect(card, &PosterCard::activated, this, [this, id] { emit playRequested(id); });
            recentLayout->addWidget(card);
        }
    }
    recentLayout->addStretch(1);
}

// ------------------------------------------------------------- LibraryPage
LibraryPage::LibraryPage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    setObjectName(QStringLiteral("Page"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 20);
    root->setSpacing(10);

    auto* header = new QHBoxLayout();
    auto* titles = new QVBoxLayout();
    auto* tag = new QLabel(app_.text("library"), this);
    tag->setFont(Theme::instance().monoFont(9));
    tag->setStyleSheet(QStringLiteral("color:%1; letter-spacing:1.6px;").arg(Theme::hex(Theme::instance().colors().amber)));
    titles->addWidget(tag);
    counter_ = new Label(QStringLiteral("0"), this);
    titles->addWidget(counter_->label());
    header->addLayout(titles);
    header->addStretch(1);

    auto* addFolder = new Btn(app_.text("openFolder"), Btn::Default, this);
    addFolder->setIconName(QStringLiteral("folder"));
    connect(addFolder, &QPushButton::clicked, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, app_.text("openFolder"));
        if (folder.isEmpty()) return;
        QString error;
        if (app_.addFolder(folder, true, error)) refresh();
    });
    header->addWidget(addFolder);

    auto* network = new Btn(app_.text("network"), Btn::Default, this);
    network->setIconName(QStringLiteral("columns"));
    connect(network, &QPushButton::clicked, this, [this] { openNetworkDialog(); });
    header->addWidget(network);
    root->addLayout(header);

    auto* toolbar = new QHBoxLayout();
    search_ = new QLineEdit(this);
    search_->setPlaceholderText(app_.text("search"));
    search_->setClearButtonEnabled(true);
    connect(search_, &QLineEdit::textChanged, this, [this] { applyFilter(); });
    toolbar->addWidget(search_, 2);

    const struct {
        const char* key;
        const char* label;
    } filters[] = {{"all", "all"}, {"video", "video"}, {"audio", "audio"}, {"fav", "favorites"}, {"unplayed", "unplayed"}};
    for (const auto& filter : filters) {
        auto* chip = new Chip(app_.text(filter.label), this);
        chip->setProperty("filter", filter.key);
        chip->setChecked(filter_ == QLatin1String(filter.key));
        connect(chip, &QPushButton::clicked, this, [this, chip] {
            filter_ = chip->property("filter").toString();
            for (auto* other : findChildren<QPushButton*>()) {
                if (other->property("filter").isValid()) other->setChecked(other == chip);
            }
            applyFilter();
        });
        toolbar->addWidget(chip);
    }

    auto* sortBox = new QComboBox(this);
    sortBox->addItem(app_.text("added"), QStringLiteral("added"));
    sortBox->addItem(app_.text("name"), QStringLiteral("name"));
    sortBox->addItem(app_.text("duration"), QStringLiteral("duration"));
    sortBox->addItem(app_.text("size"), QStringLiteral("size"));
    connect(sortBox, &QComboBox::currentIndexChanged, this, [this, sortBox] {
        sort_ = sortBox->currentData().toString();
        applyFilter();
    });
    toolbar->addWidget(sortBox);
    root->addLayout(toolbar);

    list_ = new QListWidget(this);
    list_->setAlternatingRowColors(false);
    list_->setUniformItemSizes(true);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const int row = list_->row(item);
        if (row >= 0 && row < static_cast<int>(visibleIds_.size())) emit playRequested(visibleIds_[static_cast<size_t>(row)]);
    });
    connect(list_, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        auto* item = list_->itemAt(pos);
        if (!item) return;
        const int row = list_->row(item);
        if (row < 0 || row >= static_cast<int>(visibleIds_.size())) return;
        const int64_t id = visibleIds_[static_cast<size_t>(row)];
        const auto record = app_.repository().findById(id);
        if (!record) return;
        QMenu menu(this);
        auto* play = menu.addAction(app_.text("play"));
        auto* favorite = menu.addAction(record->favorite ? app_.text("delete") : app_.text("favorites"));
        auto* reveal = menu.addAction(app_.text("file"));
        auto* remove = menu.addAction(app_.text("clearLibrary"));
        auto* chosen = menu.exec(list_->mapToGlobal(pos));
        if (chosen == play) emit playRequested(id);
        else if (chosen == favorite) {
            app_.repository().setFavorite(id, !record->favorite);
            refresh();
        } else if (chosen == reveal) {
            platform::revealInFileManager(QString::fromStdString(record->path));
        } else if (chosen == remove) {
            app_.repository().remove(id);
            refresh();
        }
    });
    root->addWidget(list_, 1);

    QTimer::singleShot(0, this, [this] { refresh(); });
}

void LibraryPage::refresh() { applyFilter(); }

void LibraryPage::openNetworkDialog() {
    QDialog dialog(this);
    dialog.setWindowTitle(app_.text("network"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* status = new QLabel(app_.text("searching"), &dialog);
    layout->addWidget(status);
    auto* list = new QListWidget(&dialog);
    list->setMinimumSize(640, 380);
    layout->addWidget(list, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    auto* client = new app::DlnaClient(&dialog);
    auto devices = std::make_shared<std::vector<library::DlnaDevice>>();

    client->discover(
        [this, list, status, devices](const std::vector<library::DlnaDevice>& found) {
            *devices = found;
            list->clear();
            status->setText(QStringLiteral("%1: %2").arg(app_.text("servers")).arg(found.size()));
            for (const auto& device : found) {
                auto* row = new QListWidgetItem(QString::fromStdString(device.friendlyName));
                row->setData(Qt::UserRole, QString());
                list->addItem(row);
            }
        },
        [status](const QString& error) { status->setText(error); });

    connect(list, &QListWidget::itemActivated, this, [this, client, list, status, devices](QListWidgetItem* item) {
        const QString url = item->data(Qt::UserRole).toString();
        if (!url.isEmpty()) {
            emit networkPlayRequested(url);
            return;
        }
        const int row = list->row(item);
        if (row < 0 || row >= static_cast<int>(devices->size())) return;
        const library::DlnaDevice device = (*devices)[static_cast<size_t>(row)];
        status->setText(app_.text("searching"));
        client->browse(
            device, "0",
            [this, list, status](const std::vector<library::DlnaItem>& items) {
                list->clear();
                status->setText(QStringLiteral("%1: %2").arg(app_.text("items")).arg(items.size()));
                for (const auto& entry : items) {
                    auto* row = new QListWidgetItem(QString::fromStdString(entry.title));
                    row->setData(Qt::UserRole, QString::fromStdString(entry.url));
                    list->addItem(row);
                }
            },
            [status](const QString& error) { status->setText(error); });
    });

    dialog.exec();
}

void LibraryPage::applyFilter() {
    if (!list_) return;
    library::LibraryFilter filter;
    filter.query = search_ ? search_->text().toStdString() : std::string();
    if (filter_ == "video") filter.kind = MediaKind::Video;
    else if (filter_ == "audio") filter.kind = MediaKind::Audio;
    else if (filter_ == "fav") filter.favoritesOnly = true;
    else if (filter_ == "unplayed") filter.unplayedOnly = true;
    filter.sortBy = sort_.toStdString();
    filter.descending = sort_ != "name";

    const auto rows = app_.repository().list(filter);
    visibleIds_.clear();
    list_->clear();
    for (const auto& record : rows) {
        visibleIds_.push_back(record.id);
        const QString title = QString::fromStdString(record.displayTitle());
        const QString meta = QStringLiteral("%1  ·  %2  ·  %3")
                                 .arg(QString::fromStdString(str::formatClock(record.duration, true)),
                                      QString::fromStdString(str::formatBytes(record.size)),
                                      QString::fromStdString(record.quality.empty() ? record.videoCodec : record.quality));
        auto* item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(title, meta), list_);
        item->setFont(Theme::instance().uiFont(12));
        if (record.favorite) item->setForeground(Theme::instance().colors().amber);
        if (record.missing) item->setForeground(Theme::instance().colors().danger);
    }
    if (counter_) {
        counter_->setText(QStringLiteral("%1 / %2").arg(app_.repository().count()).arg(rows.size()));
    }
}

// ----------------------------------------------------------- PlaylistsPage
PlaylistsPage::PlaylistsPage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    setObjectName(QStringLiteral("Page"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 20, 28, 20);
    root->setSpacing(10);

    auto* header = new QHBoxLayout();
    header->addWidget(heading(app_.text("playlists"), this));
    header->addStretch(1);
    auto* create = new Btn(app_.text("newPlaylist"), Btn::Primary, this);
    create->setIconName(QStringLiteral("plus"));
    connect(create, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, app_.text("newPlaylist"), app_.text("name"), QLineEdit::Normal,
                                                   {}, &ok);
        if (!ok || name.isEmpty()) return;
        app_.repository().createPlaylist(name.toStdString());
        refresh();
    });
    header->addWidget(create);
    root->addLayout(header);

    auto* body = new QHBoxLayout();
    playlists_ = new QListWidget(this);
    playlists_->setFixedWidth(240);
    items_ = new QListWidget(this);
    body->addWidget(playlists_);
    body->addWidget(items_, 1);
    root->addLayout(body, 1);

    connect(playlists_, &QListWidget::currentRowChanged, this, [this](int row) {
        items_->clear();
        const auto all = app_.repository().playlists();
        if (row < 0 || row >= static_cast<int>(all.size())) return;
        for (const auto& record : app_.repository().playlistItems(all[static_cast<size_t>(row)].id)) {
            auto* item = new QListWidgetItem(QString::fromStdString(record.displayTitle()), items_);
            item->setData(Qt::UserRole, static_cast<qlonglong>(record.id));
        }
    });
    connect(items_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        emit playRequested(item->data(Qt::UserRole).toLongLong());
    });
    refresh();
}

void PlaylistsPage::refresh() {
    if (!playlists_) return;
    const int current = playlists_->currentRow();
    playlists_->clear();
    for (const auto& playlist : app_.repository().playlists()) {
        auto* item = new QListWidgetItem(QString::fromStdString(playlist.name), playlists_);
        item->setData(Qt::UserRole, static_cast<qlonglong>(playlist.id));
        item->setToolTip(QStringLiteral("%1 %2").arg(playlist.items.size()).arg(app_.text("items")));
    }
    if (current >= 0 && current < playlists_->count()) playlists_->setCurrentRow(current);
}

// ------------------------------------------------------------ SettingsPage
SettingsPage::SettingsPage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    setObjectName(QStringLiteral("Page"));
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    categories_ = new QListWidget(this);
    categories_->setFixedWidth(220);
    categories_->addItems({app_.text("general"), app_.text("playback"), app_.text("subtitles"), app_.text("library"),
                           app_.text("advanced")});
    root->addWidget(categories_);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    stack_ = new QWidget(scroll);
    stackLayout_ = new QVBoxLayout(stack_);
    stackLayout_->setContentsMargins(26, 20, 26, 26);
    stackLayout_->setSpacing(10);
    scroll->setWidget(stack_);
    root->addWidget(scroll, 1);

    connect(categories_, &QListWidget::currentRowChanged, this, [this](int row) {
        current_ = row;
        refresh();
    });
    categories_->setCurrentRow(0);
    refresh();
}

void SettingsPage::showOrganizePreview() {
    const auto records = app_.repository().list({});
    if (records.empty()) {
        app_.toast(app_.text("organize"), app_.text("noneYet"), false);
        return;
    }
    const std::string root = app_.settings().folders.empty() ? fs::parentDir(records.front().path)
                                                            : app_.settings().folders.front();
    const auto plan = library::planRenames(records, root);

    QStringList lines;
    int movable = 0;
    int conflicts = 0;
    for (const auto& entry : plan) {
        const QString from = QString::fromStdString(entry.source);
        const QString to = QString::fromStdString(entry.target);
        if (entry.conflict) {
            ++conflicts;
            lines << QStringLiteral("[!] %1  ->  %2").arg(from, to);
        } else if (from != to) {
            ++movable;
            lines << QStringLiteral("%1  ->  %2").arg(from, to);
        }
    }

    QDialog dialog(this);
    dialog.setWindowTitle(app_.text("organize"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* summary = new QLabel(
        QStringLiteral("%1: %2   ·   %3: %4").arg(app_.text("moveFiles")).arg(movable).arg(app_.text("conflicts")).arg(conflicts),
        &dialog);
    layout->addWidget(summary);
    auto* preview = new QPlainTextEdit(&dialog);
    preview->setReadOnly(true);
    preview->setPlainText(lines.isEmpty() ? app_.text("alreadyOrganized") : lines.join(QStringLiteral("\n")));
    preview->setMinimumSize(720, 380);
    layout->addWidget(preview, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(app_.text("apply"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(movable > 0);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted) return;

    std::vector<library::RenameEntry> done;
    std::string error;
    const bool ok = library::applyRenames(plan, done, error);
    for (const auto& entry : done) {
        if (auto record = app_.repository().findById(entry.mediaId)) {
            library::MediaRecord updated = *record;
            updated.path = entry.target;
            updated.folder = fs::parentDir(entry.target);
            app_.repository().update(updated);
        }
    }
    app_.toast(app_.text("organize"), ok ? QStringLiteral("%1: %2").arg(app_.text("movedFiles")).arg(done.size())
                                         : QString::fromStdString(error),
               !ok);
    emit libraryChanged();
    refresh();
}

void SettingsPage::refresh() {
    if (!stackLayout_) return;
    while (QLayoutItem* item = stackLayout_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    QWidget* page = nullptr;
    switch (current_) {
        case 0: page = buildGeneral(); break;
        case 1: page = buildPlayback(); break;
        case 2: page = buildSubtitles(); break;
        case 3: page = buildLibrary(); break;
        default: page = buildAdvanced(); break;
    }
    if (page) stackLayout_->addWidget(page);
    stackLayout_->addStretch(1);
}

void SettingsPage::selectCategory(int row) {
    if (categories_ && row >= 0 && row < categories_->count()) categories_->setCurrentRow(row);
}

QWidget* SettingsPage::buildGeneral() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading(app_.text("general"), page));
    layout->addWidget(new SectionHead(app_.text("interface")));

    auto* language = new QComboBox(page);
    language->addItem(app_.text("lang_en"), QStringLiteral("en"));
    language->addItem(app_.text("lang_ar"), QStringLiteral("ar"));
    language->setCurrentIndex(app_.settings().language == Language::Arabic ? 1 : 0);
    connect(language, &QComboBox::currentIndexChanged, this, [this, language] {
        app_.setLanguage(language->currentData().toString() == QLatin1String("ar") ? Language::Arabic : Language::English);
        emit languageChanged();
    });
    layout->addWidget(row(app_.text("language"), language, page));

    auto* mode = new QComboBox(page);
    mode->addItem(app_.text("simple") + QStringLiteral(" / ") + app_.text("general"), QStringLiteral("simple"));
    mode->addItem(app_.text("advanced"), QStringLiteral("advanced"));
    mode->addItem(QStringLiteral("Studio"), QStringLiteral("studio"));
    mode->setCurrentIndex(app_.settings().uiMode == UiMode::Simple ? 0 : app_.settings().uiMode == UiMode::Studio ? 2 : 1);
    connect(mode, &QComboBox::currentIndexChanged, this, [this, mode] {
        const QString value = mode->currentData().toString();
        app_.settings().uiMode = value == QLatin1String("simple") ? UiMode::Simple
                               : value == QLatin1String("studio") ? UiMode::Studio
                                                                  : UiMode::Advanced;
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("experienceProfile"), mode, page));

    auto* contrast = new Toggle(app_.settings().highContrast, page);
    connect(contrast, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().highContrast = on;
        Theme::instance().setHighContrast(on);
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("highContrast"), contrast, page));

    layout->addWidget(new SectionHead(app_.text("session")));
    auto* resume = new Toggle(app_.settings().autoResume, page);
    connect(resume, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().autoResume = on;
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("autoResume"), resume, page));

    auto* autoplay = new Toggle(app_.settings().autoplayNext, page);
    connect(autoplay, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().autoplayNext = on;
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("autoplayNext"), autoplay, page));
    return page;
}

QWidget* SettingsPage::buildPlayback() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading(app_.text("playback"), page));
    layout->addWidget(new SectionHead(app_.text("performance")));

    auto* perf = new QComboBox(page);
    for (const auto mode : {PerfMode::Low, PerfMode::Balanced, PerfMode::Quality, PerfMode::Performance}) {
        perf->addItem(QString::fromLatin1(perfModeName(mode)), static_cast<int>(mode));
    }
    perf->setCurrentIndex(static_cast<int>(app_.settings().perfMode));
    connect(perf, &QComboBox::currentIndexChanged, this, [this, perf] {
        app_.settings().perfMode = static_cast<PerfMode>(perf->currentData().toInt());
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("playbackMode"), perf, page));

    auto* hwdec = new QComboBox(page);
    for (const auto mode : {HwDecMode::AutoSafe, HwDecMode::D3D11, HwDecMode::DXVA2, HwDecMode::NvDec, HwDecMode::Off}) {
        hwdec->addItem(QString::fromLatin1(hwdecName(mode)), static_cast<int>(mode));
    }
    hwdec->setCurrentIndex(static_cast<int>(app_.settings().hwdec));
    connect(hwdec, &QComboBox::currentIndexChanged, this, [this, hwdec] {
        app_.settings().hwdec = static_cast<HwDecMode>(hwdec->currentData().toInt());
        app_.engine().setHwDec(app_.settings().hwdec);
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("hwdec"), hwdec, page));

    auto* passthrough = new Toggle(app_.settings().audioPassthrough, page);
    connect(passthrough, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().audioPassthrough = on;
        app_.saveSettings();
        app_.applyAudioSettings();
    });
    layout->addWidget(row(app_.text("passthrough"), passthrough, page));
    auto* passthroughHint = new QLabel(app_.text("passthroughHint"), page);
    passthroughHint->setWordWrap(true);
    passthroughHint->setFont(Theme::instance().uiFont(10));
    passthroughHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(passthroughHint);

    auto addSettingToggle = [&](const char* labelKey, bool value, auto onChange, const char* hintKey) {
        auto* toggle = new Toggle(value, page);
        connect(toggle, &QPushButton::toggled, this, [this, onChange](bool on) {
            onChange(on);
            app_.saveSettings();
        });
        layout->addWidget(row(app_.text(labelKey), toggle, page));
        if (hintKey) {
            auto* hint = new QLabel(app_.text(hintKey), page);
            hint->setWordWrap(true);
            hint->setFont(Theme::instance().uiFont(10));
            hint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
            layout->addWidget(hint);
        }
    };

    addSettingToggle("volumeBoost", app_.settings().boostQuiet,
                     [this](bool on) {
                         app_.settings().boostQuiet = on;
                         app_.applyAudioSettings();
                     },
                     "volumeBoostHint");
    addSettingToggle("nightMode", app_.settings().nightMode,
                     [this](bool on) {
                         app_.settings().nightMode = on;
                         app_.applyAudioSettings();
                     },
                     "nightModeHint");

    auto* clipWarn = new QLabel(app_.text("volumeWarn"), page);
    clipWarn->setWordWrap(true);
    clipWarn->setFont(Theme::instance().uiFont(10));
    clipWarn->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    layout->addWidget(clipWarn);

    addSettingToggle("rememberPerFile", app_.settings().rememberPerFile,
                     [this](bool on) {
                         app_.settings().rememberPerFile = on;
                         if (!on) {
                             app_.settings().perFile.clear();
                         }
                     },
                     "rememberPerFileHint");
    addSettingToggle("alwaysOnTop", app_.settings().alwaysOnTop,
                     [this](bool on) { app_.settings().alwaysOnTop = on; }, "alwaysOnTopHint");

    auto* defaultButton = new Btn(app_.text("defaultPlayer"), Btn::Default, page);
    auto* defaultStatus = new QLabel(page);
    defaultStatus->setWordWrap(true);
    defaultStatus->setFont(Theme::instance().uiFont(10));
    defaultStatus->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    connect(defaultButton, &QPushButton::clicked, this, [this, defaultStatus] {
        std::string error;
        if (!app_.registerFileAssociations(error)) {
            defaultStatus->setText(app_.text("defaultPlayerFail").arg(QString::fromStdString(error)));
            return;
        }
        std::string openError;
        if (!app_.openDefaultAppsSettings(openError)) {
            defaultStatus->setText(app_.text("defaultPlayerFail").arg(QString::fromStdString(openError)));
            return;
        }
        defaultStatus->setText(app_.text("defaultPlayerDone"));
    });
    auto* removeButton = new Btn(app_.text("defaultPlayerRemove"), Btn::Bare, page);
    connect(removeButton, &QPushButton::clicked, this, [this, defaultStatus] {
        std::string error;
        if (!app_.unregisterFileAssociations(error)) {
            defaultStatus->setText(app_.text("defaultPlayerFail").arg(QString::fromStdString(error)));
            return;
        }
        defaultStatus->setText(app_.text("defaultPlayerRemoved"));
    });
    auto* defaultActions = new QWidget(page);
    auto* defaultActionsLayout = new QHBoxLayout(defaultActions);
    defaultActionsLayout->setContentsMargins(0, 0, 0, 0);
    defaultActionsLayout->setSpacing(8);
    defaultActionsLayout->addWidget(defaultButton);
    defaultActionsLayout->addWidget(removeButton);
    defaultActionsLayout->addStretch(1);
    // Registering the file types is what puts MSS Player in Explorer's Open with
    // menu; it happens once on first run unless this is turned off.
    auto* registerToggle = new Toggle(app_.settings().registerFileTypes, page);
    connect(registerToggle, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().registerFileTypes = on;
        app_.saveSettings();
        if (on && !app_.settings().fileTypesRegistered) app_.ensureFileTypeRegistration();
    });
    layout->addWidget(row(app_.text("registerFileTypes"), registerToggle, page));
    auto* registerHint = new QLabel(app_.text("registerFileTypesHint"), page);
    registerHint->setWordWrap(true);
    registerHint->setFont(Theme::instance().uiFont(10));
    registerHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(registerHint);

    layout->addWidget(row(app_.text("defaultPlayerRow"), defaultActions, page));
    auto* defaultHint = new QLabel(app_.text("defaultPlayerHint"), page);
    defaultHint->setWordWrap(true);
    defaultHint->setFont(Theme::instance().uiFont(10));
    defaultHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(defaultHint);
    layout->addWidget(defaultStatus);

    // No stored enum is ever shown raw: every value a combo displays comes through
    // the translation table, and the stored key stays the same in every language.
    auto* tone = new QComboBox(page);
    for (const auto& entry : {std::make_pair("auto", "toneAuto"), std::make_pair("bt.2390", "toneBt2390"),
                              std::make_pair("mobius", "toneMobius"), std::make_pair("reinhard", "toneReinhard"),
                              std::make_pair("clip", "toneClip")}) {
        tone->addItem(app_.text(entry.second), QString::fromLatin1(entry.first));
    }
    tone->setCurrentIndex(std::max(0, tone->findData(QString::fromStdString(app_.settings().toneMapping))));
    connect(tone, &QComboBox::currentIndexChanged, this, [this, tone] {
        app_.settings().toneMapping = tone->currentData().toString().toStdString();
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("toneMapping"), tone, page));

    // One setting with a choice, not two switches: two CNN chains stacked is
    // worse than either one, and "off" has to be unambiguous.
    auto* shaderMode = new QComboBox(page);
    shaderMode->addItem(app_.text("shaderOff"), QStringLiteral("off"));
    shaderMode->addItem(app_.text("shaderLight"), QStringLiteral("light"));
    shaderMode->addItem(app_.text("shaderAnime"), QStringLiteral("anime"));
    shaderMode->addItem(app_.text("shaderLive"), QStringLiteral("live"));
    shaderMode->setCurrentIndex(
        std::max(0, shaderMode->findData(QString::fromStdString(app_.settings().shaderMode))));
    auto* shaderHint = new QLabel(page);
    shaderHint->setWordWrap(true);
    shaderHint->setFont(Theme::instance().uiFont(10));
    shaderHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    const auto refreshShaderHint = [this, shaderHint](const QString& mode) {
        if (mode == QStringLiteral("light")) shaderHint->setText(app_.text("shaderLightHint"));
        else if (mode == QStringLiteral("anime")) shaderHint->setText(app_.text("animeShadersHint"));
        else if (mode == QStringLiteral("live")) shaderHint->setText(app_.text("shaderLiveHint"));
        else shaderHint->setText(app_.text("shaderOffHint"));
    };
    refreshShaderHint(shaderMode->currentData().toString());
    connect(shaderMode, &QComboBox::currentTextChanged, this, [this, shaderMode, refreshShaderHint](const QString&) {
        const QString mode = shaderMode->currentData().toString();
        app_.settings().shaderMode = mode.toStdString();
        app_.saveSettings();
        refreshShaderHint(mode);
    });
    layout->addWidget(row(app_.text("shaderMode"), shaderMode, page));
    layout->addWidget(shaderHint);

    auto* autoUpscale = new QComboBox(page);
    autoUpscale->addItem(app_.text("autoUpscaleAuto"), static_cast<int>(media::AutoUpscaleMode::Auto));
    autoUpscale->addItem(app_.text("autoUpscaleAlways"), static_cast<int>(media::AutoUpscaleMode::Always));
    autoUpscale->addItem(app_.text("autoUpscaleOffMode"), static_cast<int>(media::AutoUpscaleMode::Off));
    autoUpscale->setCurrentIndex(std::max(0, autoUpscale->findData(static_cast<int>(app_.settings().autoUpscale))));
    connect(autoUpscale, &QComboBox::currentIndexChanged, this, [this, autoUpscale] {
        app_.settings().autoUpscale = static_cast<media::AutoUpscaleMode>(autoUpscale->currentData().toInt());
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("autoUpscale"), autoUpscale, page));
    auto* autoUpscaleHint = new QLabel(app_.text("autoUpscaleHint"), page);
    autoUpscaleHint->setWordWrap(true);
    autoUpscaleHint->setFont(Theme::instance().uiFont(10));
    autoUpscaleHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(autoUpscaleHint);

    auto* fit = new QComboBox(page);
    for (const auto& entry : {std::make_pair(FitMode::Contain, "fitScreen"), std::make_pair(FitMode::Cover, "fillScreen"),
                              std::make_pair(FitMode::Stretch, "stretch"),
                              std::make_pair(FitMode::Original, "original")}) {
        fit->addItem(app_.text(entry.second), static_cast<int>(entry.first));
    }
    fit->setCurrentIndex(static_cast<int>(app_.settings().fit));
    connect(fit, &QComboBox::currentIndexChanged, this, [this, fit] {
        app_.settings().fit = static_cast<FitMode>(fit->currentData().toInt());
        app_.saveSettings();
    });
    // "Scaling" and "zoom" are the same word in Arabic, and zoom is now a feature
    // he asked for by name: this row is about how the picture fills the screen.
    layout->addWidget(row(app_.text("aspectMode"), fit, page));

    auto* repeat = new QComboBox(page);
    repeat->addItem(app_.text("repeatOff"), QStringLiteral("off"));
    repeat->addItem(app_.text("repeatOne"), QStringLiteral("one"));
    repeat->addItem(app_.text("repeatAll"), QStringLiteral("all"));
    repeat->setCurrentIndex(app_.settings().repeat == RepeatMode::One ? 1 : app_.settings().repeat == RepeatMode::All ? 2 : 0);
    connect(repeat, &QComboBox::currentIndexChanged, this, [this, repeat] {
        const QString value = repeat->currentData().toString();
        app_.settings().repeat = value == QLatin1String("one") ? RepeatMode::One
                               : value == QLatin1String("all") ? RepeatMode::All
                                                              : RepeatMode::Off;
        app_.playback().setRepeat(app_.settings().repeat);
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("repeat"), repeat, page));

    auto* cache = new KnobRow(app_.text("videoCache"), 64, 4096, static_cast<double>(app_.settings().demuxerCacheMb), " MB", page);
    connect(cache, &KnobRow::valueChanged, this, [this](double value) {
        app_.settings().demuxerCacheMb = static_cast<int64_t>(value);
        app_.saveSettings();
    });
    layout->addWidget(cache);
    return page;
}

QWidget* SettingsPage::buildSubtitles() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading(app_.text("subtitles"), page));
    layout->addWidget(new SectionHead(app_.text("subtitles"), app_.text("subDelay")));

    auto* size = new KnobRow(app_.text("subSize"), 12, 120, app_.settings().subtitle.size, " px", page);
    connect(size, &KnobRow::valueChanged, this, [this](double value) {
        app_.settings().subtitle.size = static_cast<int>(value);
        app_.saveSettings();
    });
    layout->addWidget(size);

    auto* offset = new KnobRow(app_.text("subPosition"), 0, 300, app_.settings().subtitle.offset, " px", page);
    connect(offset, &KnobRow::valueChanged, this, [this](double value) {
        app_.settings().subtitle.offset = static_cast<int>(value);
        app_.saveSettings();
    });
    layout->addWidget(offset);

    auto* delay = new KnobRow(app_.text("subDelay"), -20, 20, app_.settings().subtitle.delaySec, " s", page);
    connect(delay, &KnobRow::valueChanged, this, [this](double value) {
        app_.settings().subtitle.delaySec = value;
        app_.saveSettings();
    });
    layout->addWidget(delay);

    auto* dir = new QComboBox(page);
    dir->addItem(app_.text("subAuto"), QStringLiteral("auto"));
    dir->addItem(app_.text("subRtl"), QStringLiteral("rtl"));
    dir->addItem(app_.text("subLtr"), QStringLiteral("ltr"));
    const QString current = QString::fromStdString(app_.settings().subtitle.direction);
    dir->setCurrentIndex(current == QLatin1String("rtl") ? 1 : current == QLatin1String("ltr") ? 2 : 0);
    connect(dir, &QComboBox::currentIndexChanged, this, [this, dir] {
        app_.settings().subtitle.direction = dir->currentData().toString().toStdString();
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("subDir"), dir, page));
    return page;
}

QWidget* SettingsPage::buildLibrary() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading(app_.text("library"), page));
    layout->addWidget(new SectionHead(app_.text("library"), app_.text("addedFolder")));

    for (const auto& folder : app_.repository().folders()) {
        auto* line = new QHBoxLayout();
        auto* label = new QLabel(QString::fromStdString(folder.path), page);
        label->setFont(Theme::instance().monoFont(10));
        line->addWidget(label, 1);
        auto* remove = new Btn(app_.text("delete"), Btn::Danger, page);
        const int64_t id = folder.id;
        const QString path = QString::fromStdString(folder.path);
        connect(remove, &QPushButton::clicked, this, [this, id, path] {
            app_.repository().removeFolder(id);
            auto& folders = app_.settings().folders;
            folders.erase(std::remove(folders.begin(), folders.end(), path.toStdString()), folders.end());
            app_.saveSettings();
            refresh();
            emit libraryChanged();
        });
        line->addWidget(remove);
        layout->addLayout(line);
    }

    auto* organize = new Btn(app_.text("organize"), Btn::Default, page);
    connect(organize, &QPushButton::clicked, this, [this] { showOrganizePreview(); });
    layout->addWidget(organize);

    auto* scan = new Btn(app_.text("refresh"), Btn::Default, page);
    connect(scan, &QPushButton::clicked, this, [this] {
        app_.scanAllFolders();
        emit libraryChanged();
    });
    layout->addWidget(scan);

    auto* thumbs = new KnobRow(app_.text("thumbCache"), 0, 2048, app_.settings().thumbCacheMb, " MB", page);
    connect(thumbs, &KnobRow::valueChanged, this, [this](double value) {
        app_.settings().thumbCacheMb = static_cast<int>(value);
        app_.saveSettings();
    });
    layout->addWidget(thumbs);

    auto* watcher = new Toggle(app_.settings().watchFolders, page);
    connect(watcher, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().watchFolders = on;
        app_.saveSettings();
    });
    layout->addWidget(row(QStringLiteral("Folder watching"), watcher, page));
    return page;
}

QWidget* SettingsPage::buildAdvanced() {
    auto* page = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(heading(app_.text("advanced"), page));
    layout->addWidget(new SectionHead(app_.text("engine"), QStringLiteral("C++20 · Qt 6 · libmpv · FFmpeg · SQLite · CMake")));

    auto* info = new QLabel(page);
    info->setWordWrap(true);
    info->setFont(Theme::instance().monoFont(10));
    info->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    const std::string probeTool = !app_.probe().ffprobePath().empty() ? app_.probe().ffprobePath()
                                    : !app_.probe().ffmpegPath().empty() ? app_.probe().ffmpegPath()
                                                                         : std::string("not found");
    info->setText(QStringLiteral("MSS Player %1\n%2\nGPU: %3\nprobe: %4\nlibmpv: %5")
                      .arg(QString::fromLatin1(MSS_VERSION_STRING), QString::fromStdString(app_.engine().backendName()),
                           QString::fromStdString(app_.hardware().gpu.name),
                           QString::fromStdString(probeTool),
                           QString::fromStdString(app_.engine().backendName())));
    layout->addWidget(info);

    // Phone remote: a local HTTP page with a PIN, off by default.
    auto* remoteStatus = new QLabel(page);
    remoteStatus->setWordWrap(true);
    remoteStatus->setFont(Theme::instance().monoFont(10));
    remoteStatus->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().amber)));
    auto updateRemoteStatus = [this, remoteStatus] {
        if (app_.remote().running()) {
            remoteStatus->setText(app_.text("remoteRunning").arg(app_.remote().url()));
        } else {
            remoteStatus->setText(app_.text("remoteOff"));
        }
    };
    auto* remote = new Toggle(app_.settings().remoteEnabled, page);
    connect(remote, &QPushButton::toggled, this, [this, updateRemoteStatus](bool on) {
        app_.settings().remoteEnabled = on;
        if (on) {
            QString error;
            if (!app_.remote().start(static_cast<quint16>(app_.settings().remotePort), error)) {
                app_.remote().regeneratePin();
                QString retryError;
                if (!app_.remote().start(static_cast<quint16>(app_.settings().remotePort + 1), retryError)) {
                    app_.settings().remoteEnabled = false;
                }
            }
        } else {
            app_.remote().stop();
        }
        app_.saveSettings();
        updateRemoteStatus();
    });
    layout->addWidget(row(app_.text("remoteTitle"), remote, page));
    auto* remoteHint = new QLabel(app_.text("remoteHint"), page);
    remoteHint->setWordWrap(true);
    remoteHint->setFont(Theme::instance().uiFont(10));
    remoteHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(remoteHint);
    layout->addWidget(remoteStatus);
    updateRemoteStatus();

    // Desktop shortcut: Windows has no installer here, so the app places one
    // icon on the desktop itself on first launch. This switch is the opt-out.
    auto* shortcut = new Toggle(app_.settings().createDesktopShortcut, page);
    connect(shortcut, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().createDesktopShortcut = on;
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("desktopShortcut"), shortcut, page));
    auto* shortcutHint = new QLabel(app_.text("desktopShortcutHint"), page);
    shortcutHint->setWordWrap(true);
    shortcutHint->setFont(Theme::instance().uiFont(10));
    shortcutHint->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(shortcutHint);
    auto* shortcutBtn = new Btn(app_.text("desktopShortcutNow"), Btn::Default, page);
    connect(shortcutBtn, &QPushButton::clicked, this, [this] {
        std::string shortcutPath;
        std::string shortcutError;
        if (app_.createDesktopShortcutNow(shortcutPath, shortcutError)) {
            app_.settings().desktopShortcutCreated = true;
            app_.saveSettings();
            app_.toast(app_.text("desktopShortcut"), app_.text("desktopShortcutMade"), false);
        } else {
            app_.toast(app_.text("desktopShortcut"),
                       app_.text("desktopShortcutFail").arg(QString::fromStdString(shortcutError)), true);
        }
    });
    layout->addWidget(shortcutBtn);

    auto* logging = new Toggle(app_.settings().logging, page);
    connect(logging, &QPushButton::toggled, this, [this](bool on) {
        app_.settings().logging = on;
        app_.saveSettings();
    });
    layout->addWidget(row(app_.text("logging"), logging, page));

    auto* exportBtn = new Btn(app_.text("export"), Btn::Default, page);
    connect(exportBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(this, app_.text("export"), QStringLiteral("mss-settings.json"));
        if (path.isEmpty()) return;
        app_.settingsStore().exportTo(path.toStdString());
    });
    layout->addWidget(exportBtn);

    auto* importBtn = new Btn(app_.text("import"), Btn::Default, page);
    connect(importBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, app_.text("import"));
        if (path.isEmpty()) return;
        app_.settingsStore().importFrom(path.toStdString());
        app_.saveSettings();
        refresh();
        emit languageChanged();
    });
    layout->addWidget(importBtn);

    auto* resetBtn = new Btn(app_.text("restoreDefaults"), Btn::Danger, page);
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        app_.settingsStore().reset();
        app_.saveSettings();
        refresh();
        emit languageChanged();
    });
    layout->addWidget(resetBtn);
    return page;
}

}  // namespace mss::ui

namespace mss::ui {

ToolsPage::ToolsPage(app::Application& app, QWidget* parent) : QWidget(parent), app_(app) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 18, 22, 18);
    layout->setSpacing(10);

    layout->addWidget(new SectionHead(app_.text("toolbox"), app_.text("toolboxHint")));

    task_ = new QComboBox(this);
    task_->addItem(app_.text("tbConvert"), static_cast<int>(media::ToolboxTask::Convert));
    task_->addItem(app_.text("tbExtractAudio"), static_cast<int>(media::ToolboxTask::ExtractAudio));
    task_->addItem(app_.text("tbExtractFrames"), static_cast<int>(media::ToolboxTask::ExtractFrames));
    task_->addItem(app_.text("tbContactSheet"), static_cast<int>(media::ToolboxTask::ContactSheet));
    task_->addItem(app_.text("tbSubtitleFix"), static_cast<int>(media::ToolboxTask::SubtitleFix));
    task_->addItem(app_.text("tbIntegrity"), static_cast<int>(media::ToolboxTask::IntegrityCheck));
    layout->addWidget(row(app_.text("tbTask"), task_, this));

    input_ = new QLineEdit(this);
    auto* inputRow = new QWidget(this);
    auto* inputLayout = new QHBoxLayout(inputRow);
    inputLayout->setContentsMargins(0, 0, 0, 0);
    inputLayout->addWidget(input_, 1);
    auto* inputButton = new Btn(app_.text("browse"), Btn::Bare, inputRow);
    connect(inputButton, &QPushButton::clicked, this, &ToolsPage::browseInput);
    inputLayout->addWidget(inputButton);
    layout->addWidget(row(app_.text("file"), inputRow, this));

    output_ = new QLineEdit(this);
    auto* outputRow = new QWidget(this);
    auto* outputLayout = new QHBoxLayout(outputRow);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    outputLayout->addWidget(output_, 1);
    auto* outputButton = new Btn(app_.text("browse"), Btn::Bare, outputRow);
    connect(outputButton, &QPushButton::clicked, this, &ToolsPage::browseOutput);
    outputLayout->addWidget(outputButton);
    layout->addWidget(row(app_.text("tbOutput"), outputRow, this));

    auto* buttons = new QHBoxLayout();
    run_ = new Btn(app_.text("tbRun"), Btn::Primary, this);
    connect(run_, &QPushButton::clicked, this, &ToolsPage::runTask);
    cancel_ = new Btn(app_.text("tbCancel"), Btn::Bare, this);
    cancel_->setEnabled(false);
    connect(cancel_, &QPushButton::clicked, this, &ToolsPage::cancelTask);
    buttons->addWidget(run_);
    buttons->addWidget(cancel_);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    progress_ = new QProgressBar(this);
    progress_->setRange(0, 100);
    progress_->setValue(0);
    layout->addWidget(progress_);
    status_ = new QLabel(this);
    status_->setFont(Theme::instance().monoFont(10));
    status_->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::hex(Theme::instance().colors().mut)));
    layout->addWidget(status_);

    log_ = new QPlainTextEdit(this);
    log_->setReadOnly(true);
    log_->setFont(Theme::instance().monoFont(10));
    log_->setFixedHeight(120);
    layout->addWidget(log_);

    layout->addWidget(new SectionHead(app_.text("tbRename"), app_.text("tbRenameHint")));
    renamePrefix_ = new QLineEdit(this);
    renamePrefix_->setPlaceholderText(app_.text("tbPrefix"));
    layout->addWidget(renamePrefix_);
    renamePreview_ = new QListWidget(this);
    renamePreview_->setFixedHeight(120);
    layout->addWidget(renamePreview_);
    auto* renameButtons = new QHBoxLayout();
    auto* pickFiles = new Btn(app_.text("tbPickFiles"), Btn::Bare, this);
    connect(pickFiles, &QPushButton::clicked, this, [this] {
        renameFiles_ = QFileDialog::getOpenFileNames(this, app_.text("tbPickFiles"));
        refreshRenamePreview();
    });
    auto* applyRename = new Btn(app_.text("apply"), Btn::Primary, this);
    connect(applyRename, &QPushButton::clicked, this, &ToolsPage::applyRename);
    renameButtons->addWidget(pickFiles);
    renameButtons->addWidget(applyRename);
    renameButtons->addStretch(1);
    layout->addLayout(renameButtons);
    layout->addStretch(1);

    connect(renamePrefix_, &QLineEdit::textChanged, this, [this] { refreshRenamePreview(); });
}

QString ToolsPage::ffmpegPath() const {
    return QString::fromStdString(findExecutable("ffmpeg", fs::executableDir()));
}

void ToolsPage::refresh() {}

void ToolsPage::browseInput() {
    const QString file = pickMediaFile(this, app_.text("openFile"));
    if (file.isEmpty()) return;
    input_->setText(file);
    if (output_->text().isEmpty()) {
        output_->setText(QFileInfo(file).absolutePath() + QStringLiteral("/out") + QFileInfo(file).suffix().prepend('.'));
    }
}

void ToolsPage::browseOutput() {
    const QString file = QFileDialog::getSaveFileName(this, app_.text("tbOutput"));
    if (!file.isEmpty()) output_->setText(file);
}

void ToolsPage::runTask() {
    if (process_) return;
    const QString input = input_->text().trimmed();
    const QString output = output_->text().trimmed();
    const auto task = static_cast<media::ToolboxTask>(task_->currentData().toInt());
    if (input.isEmpty()) {
        status_->setText(app_.text("tbNeedInput"));
        return;
    }
    if (task != media::ToolboxTask::IntegrityCheck && output.isEmpty()) {
        status_->setText(app_.text("tbNeedOutput"));
        return;
    }
    media::ToolboxRequest request;
    request.task = task;
    request.input = input.toStdString();
    request.output = output.toStdString();
    if (task == media::ToolboxTask::Convert) {
        request.format = QFileInfo(output).suffix().toStdString();
    } else if (task == media::ToolboxTask::ExtractAudio) {
        const QString suffix = QFileInfo(output).suffix().toLower();
        request.audioFormat = suffix == QStringLiteral("flac") ? "flac" : "mp3";
    }

    durationSec_ = 0.0;
    if (const auto probed = app_.probe().probe(request.input); probed.ok) durationSec_ = probed.info.durationSec;

    auto args = media::buildToolboxArgs(request);
    QStringList list;
    for (const auto& arg : args) list << QString::fromStdString(arg);

    log_->clear();
    progress_->setValue(0);
    status_->setText(app_.text("tbRunning"));
    process_ = new QProcess(this);
    process_->setProcessChannelMode(QProcess::MergedChannels);
#ifdef Q_OS_WIN
    // ffmpeg is a console program. Started from a GUI process on Windows it
    // opens its own console window unless it is told not to, which the user saw
    // as a black window flashing open and shut on every run.
    process_->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= 0x08000000;  // CREATE_NO_WINDOW
    });
#endif
    connect(process_, &QProcess::readyReadStandardOutput, this, [this] {
        const QString text = QString::fromUtf8(process_->readAllStandardOutput());
        log_->appendPlainText(text.trimmed());
        for (const auto& line : text.split('\n')) {
            bool done = false;
            const double fraction = media::parseFfmpegProgress(line.toStdString(), durationSec_, done);
            if (fraction >= 0.0) progress_->setValue(static_cast<int>(fraction * 100.0));
            if (done) progress_->setValue(100);
        }
    });
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        cancel_->setEnabled(false);
        run_->setEnabled(true);
        if (code == 0) {
            progress_->setValue(100);
            status_->setText(app_.text("tbDone"));
        } else {
            status_->setText(app_.text("tbFailed").arg(code));
        }
        process_->deleteLater();
        process_ = nullptr;
    });
    cancel_->setEnabled(true);
    run_->setEnabled(false);
    process_->start(ffmpegPath(), list);
}

void ToolsPage::cancelTask() {
    if (!process_) return;
    process_->kill();
    status_->setText(app_.text("tbCancelled"));
}

void ToolsPage::refreshRenamePreview() {
    if (!renamePreview_) return;
    renamePreview_->clear();
    if (renameFiles_.isEmpty()) return;
    std::vector<std::string> paths;
    for (const auto& file : renameFiles_) paths.push_back(file.toStdString());
    const auto plan = media::planBatchRename(paths, renamePrefix_->text().toStdString(), 1, true);
    for (const auto& item : plan) {
        renamePreview_->addItem(QStringLiteral("%1  →  %2")
                                    .arg(QFileInfo(QString::fromStdString(item.from)).fileName(),
                                         QFileInfo(QString::fromStdString(item.to)).fileName()));
    }
}

void ToolsPage::applyRename() {
    if (renameFiles_.isEmpty()) return;
    std::vector<std::string> paths;
    for (const auto& file : renameFiles_) paths.push_back(file.toStdString());
    const auto plan = media::planBatchRename(paths, renamePrefix_->text().toStdString(), 1, true);
    int renamed = 0;
    for (const auto& item : plan) {
        std::error_code error;
        std::filesystem::rename(item.from, item.to, error);
        if (!error) ++renamed;
    }
    status_->setText(app_.text("tbRenamed").arg(renamed));
    renameFiles_.clear();
    refreshRenamePreview();
}

}  // namespace mss::ui
