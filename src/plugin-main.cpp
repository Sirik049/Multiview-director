/*
OBS Multiview Director
V015.2 - Public Beta 1 candidate (0.15.0-beta.1)
Created by SirikStudios
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <graphics/graphics.h>

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QBoxLayout>
#include <QMargins>
#include <QGridLayout>
#include <QScrollArea>
#include <QTimer>
#include <QPointer>
#include <QWindow>
#include <QEvent>
#include <QPlatformSurfaceEvent>
#include <QMouseEvent>
#include <QHideEvent>
#include <QShowEvent>
#include <QMoveEvent>
#include <QRegion>
#include <QPaintEngine>
#include <QPaintEvent>
#include <QSizePolicy>
#include <QList>
#include <QStringList>
#include <QSpinBox>
#include <QSettings>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QLockFile>
#include <QFontMetrics>
#include <QComboBox>
#include <QCheckBox>
#include <QSignalBlocker>
#include <QElapsedTimer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QDropEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QMimeData>
#include <QHash>
#include <QSet>
#include <QVariant>
#include <QCryptographicHash>
#include <QUuid>
#include <QToolButton>
#include <QButtonGroup>
#include <QPalette>
#include <QItemSelectionModel>
#include <QScrollBar>
#include <QResizeEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QIcon>
#include <QFont>
#include <QApplication>
#include <QCursor>
#include <QMenu>
#include <QAction>
#include <QContextMenuEvent>
#include <functional>
#include <utility>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

// Resolve the storage root through OBS rather than the process-wide Qt user
// scope. In portable mode OBS supplies its own configuration directory.
// This path is initialized before constructing the dock and is never changed
// during its lifetime. Migration only reads the previous module in this OBS root.
static QString directorSettingsPath;

static bool initializeDirectorSettings()
{
    char *rawPath=obs_module_config_path("settings.ini");
    const QString suppliedPath=rawPath ? QString::fromUtf8(rawPath) : QString();
    if(rawPath) bfree(rawPath);
    if(suppliedPath.isEmpty()) {
        obs_log(LOG_ERROR,"Multiview Director: OBS configuration path unavailable; not using shared settings.");
        return false;
    }
    // Portable OBS can return a relative path (e.g. ../../config/...).
    // Freeze its absolute location now, while OBS is initializing.
    const QString path=QDir::cleanPath(QFileInfo(suppliedPath).absoluteFilePath());
    const QFileInfo target(path);
    if(!QDir().mkpath(target.absolutePath())) {
        obs_log(LOG_ERROR,"Multiview Director: cannot create configuration directory.");
        return false;
    }

    // Serialize the one-time migration if two processes start against the same
    // OBS configuration root. QSettings uses its own separate write lock.
    QLockFile migrationLock(path+QStringLiteral(".migration.lock"));
    if(!migrationLock.tryLock(1000)) {
        obs_log(LOG_ERROR,"Multiview Director: cannot acquire configuration migration lock.");
        return false;
    }
    // The distributed module has a new name. Import only the previous
    // module's settings from the SAME OBS configuration root. Never import
    // the old process-wide Qt store into a clean public installation.
    if(!QFileInfo::exists(path)) {
        const QDir moduleDir(target.absolutePath());
        if(moduleDir.dirName()==QStringLiteral("multiview-director")) {
            const QString previousPath=QDir::cleanPath(moduleDir.absoluteFilePath(
                QStringLiteral("../plugintemplate-for-obs/settings.ini")));
            const QFileInfo previous(previousPath);
            if(previous.exists()) {
                if(!previous.isFile() || !previous.isReadable()) {
                    obs_log(LOG_ERROR,"Multiview Director: previous configuration is not readable; migration aborted.");
                    return false;
                }
                QSettings previousSettings(previousPath,QSettings::IniFormat);
                previousSettings.setFallbacksEnabled(false);
                previousSettings.sync();
                // Force the parser to read the saved values before copying.
                for(const auto &key:previousSettings.allKeys())
                    (void)previousSettings.value(key);
                if(previousSettings.status()!=QSettings::NoError) {
                    obs_log(LOG_ERROR,"Multiview Director: previous configuration cannot be parsed; migration aborted.");
                    return false;
                }
                QFile input(previousPath);
                QSaveFile output(path);
                output.setDirectWriteFallback(false);
                if(!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
                    obs_log(LOG_ERROR,"Multiview Director: cannot copy previous configuration.");
                    return false;
                }
                const QByteArray bytes=input.readAll();
                if(input.error()!=QFileDevice::NoError || output.write(bytes)!=bytes.size() || !output.commit()) {
                    obs_log(LOG_ERROR,"Multiview Director: previous configuration copy failed.");
                    return false;
                }
                obs_log(LOG_INFO,"Multiview Director: migrated settings from previous module in this OBS configuration root.");
            }
        }
    }
    const QFileInfo existing(path);
    const bool alreadyExists=existing.exists();
    if(alreadyExists && (!existing.isFile() || !existing.isReadable() || !existing.isWritable())) {
        obs_log(LOG_ERROR,"Multiview Director: existing configuration is not a readable/writable file.");
        return false;
    }
    QSettings isolated(path,QSettings::IniFormat);
    isolated.setFallbacksEnabled(false);
    isolated.setAtomicSyncRequired(true);
    isolated.sync();
    if(isolated.status()!=QSettings::NoError) {
        obs_log(LOG_ERROR,"Multiview Director: cannot read isolated configuration.");
        return false;
    }

    // Retain a byte-for-byte checkpoint before the first V014.3 startup.
    // Never overwrite it; failure to create it must not modify the live file.
    if(alreadyExists) {
        const QString checkpoint=target.absolutePath()+QStringLiteral("/settings.pre-v014.3.ini");
        if(!QFileInfo::exists(checkpoint)) {
            QFile input(path);
            QSaveFile backup(checkpoint);
            backup.setDirectWriteFallback(false);
            if(!input.open(QIODevice::ReadOnly) || !backup.open(QIODevice::WriteOnly)) {
                obs_log(LOG_ERROR,"Multiview Director: cannot create configuration checkpoint.");
                return false;
            }
            const QByteArray bytes=input.readAll();
            if(input.error()!=QFileDevice::NoError || backup.write(bytes)!=bytes.size() || !backup.commit()) {
                obs_log(LOG_ERROR,"Multiview Director: configuration checkpoint failed.");
                return false;
            }
        }
    }

    if(!alreadyExists) {
        // A fresh public installation starts clean; never copy settings from
        // a different OBS installation via the historical global Qt store.
        isolated.setValue("storage/schema",1);
        isolated.sync();
        if(isolated.status()!=QSettings::NoError) {
            obs_log(LOG_ERROR,"Multiview Director: cannot initialize isolated configuration.");
            return false;
        }
        obs_log(LOG_INFO,"Multiview Director: initialized new isolated configuration.");
    }
    directorSettingsPath=path;
    obs_log(LOG_INFO,"Multiview Director configuration: %s",path.toUtf8().constData());
    return true;
}

// All ordinary settings accesses must use the explicit OBS-local INI file.
// No silent fallback to the old global configuration on I/O failure.
class DirectorSettings final : public QSettings {
public:
    DirectorSettings() : QSettings(directorSettingsPath,QSettings::IniFormat) {
        setFallbacksEnabled(false);
        setAtomicSyncRequired(true);
    }
    ~DirectorSettings() override {
        sync();
        if(status()!=QSettings::NoError)
            obs_log(LOG_WARNING,"Multiview Director: isolated configuration I/O error (%d).",int(status()));
    }
};

// Qt tooltips accept rich text. Escape dynamic source/scene names so a name
// cannot introduce markup, links or images into a tooltip.
static QString literalNameTooltip(const QString &name)
{
    QString escaped=name.toHtmlEscaped();
    escaped.replace(QStringLiteral("\n"),QStringLiteral("<br>"));
    return QStringLiteral("<qt>")+escaped+QStringLiteral("</qt>");
}

// Fixed image heights, in Qt logical pixels (75 / 100 / 150 percent).
// Old 50% preferences migrate to the smallest new preset; other presets stay.
static int nearestPreset(int height, int base)
{
    if(height<=0 || base<=0) return 100;
    const double ratio=double(height)/base;
    return ratio < 0.875 ? 75 : ratio < 1.25 ? 100 : 150;
}
static int presetHeight(int percent, int base) { return qRound(base*percent/100.0); }
static constexpr int SceneBaseHeight=90;
static constexpr int SourceBaseHeight=60;
static constexpr int MonitorPreviewMin = 90;
static constexpr int MonitorPreviewMax = 450;

// Shared, persisted appearance for both scene and source tiles.
enum class TileAppearance { Classic = 0, Minimal = 1, Strip = 2 };
static constexpr int TileInset = 3;
static constexpr int TileRadius = 4;
// These timers run on the Qt GUI thread only. No OBS output is paused.
static constexpr int GeometryQuietMs = 150;
static constexpr int GeometryLayoutMs = 50;
static constexpr int SceneTileSpacing = 2;
static constexpr int SourceTileSpacing = 2;

// Compensate for QFrame's stylesheet border in the layout margins so the
// native preview occupies the same rectangle regardless of style or state.
static void applyTileFrame(QFrame *tile, TileAppearance appearance,
                           const QString &background, const QString &accent,
                           const QString &neutral, int totalInset)
{
    const bool strip=appearance==TileAppearance::Strip;
    const int side=appearance==TileAppearance::Classic ? 2 : 1;
    const int bottom=strip ? 3 : side;
    tile->setStyleSheet(QString("QFrame#%1{background-color:%2; border:%3px solid %4;"
                                "border-bottom:%5px solid %6; border-radius:%7px;}")
        .arg(tile->objectName(),background).arg(side).arg(strip?neutral:accent).arg(bottom).arg(accent).arg(TileRadius));
    tile->layout()->setContentsMargins(totalInset-side,totalInset-side,totalInset-side,totalInset-bottom);
}

// Static organizer silhouettes: no OBS sources or live GPU previews are created.
// Match the scene tile palette and border/footer geometry used by updateState().
static QIcon appearancePreviewIcon(TileAppearance appearance)
{
    QPixmap pix(324,108);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2,2);
    const bool classic=appearance==TileAppearance::Classic;
    const bool strip=appearance==TileAppearance::Strip;
    const char *classicAccents[]={"#ef5350","#4caf50","#494c55"};
    const char *accents[]={"#e66a68","#79c98b","#494c55"};
    const char *classicBackgrounds[]={"#40282b","#243d2b","#292c34"};
    const char *classicFooters[]={"#793638","#32633d","#373a43"};
    for(int i=0;i<3;++i) {
        const qreal x=3+i*53;
        const QRectF frame(x,5,50,43);
        const QColor accent(classic?classicAccents[i]:accents[i]);
        painter.setPen(QPen(strip?QColor("#494c55"):accent,classic?2.0:1.0));
        painter.setBrush(QColor(classic?classicBackgrounds[i]:"#292c34"));
        painter.drawRoundedRect(frame,4,4);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#55585e"));
        painter.drawRect(QRectF(x+4,9,42,24));
        painter.setBrush(QColor("#858891"));
        painter.drawEllipse(QPointF(x+25,17),3.5,3.5);
        QPainterPath silhouette;
        silhouette.moveTo(x+15,33);
        silhouette.quadTo(x+15,22,x+25,22);
        silhouette.quadTo(x+35,22,x+35,33);
        silhouette.closeSubpath();
        painter.drawPath(silhouette);
        painter.setBrush(QColor(classic?classicFooters[i]:"#292c34"));
        painter.drawRoundedRect(QRectF(x+4,35,42,9),2,2);
        painter.setBrush(QColor("#c0c4cc"));
        painter.drawRoundedRect(QRectF(x+7,38,19,3),1,1);
        if(strip) {
            painter.setPen(QPen(accent,3,Qt::SolidLine,Qt::RoundCap));
            painter.drawLine(QPointF(x+3,47),QPointF(x+47,47));
        }
    }
    painter.end();
    pix.setDevicePixelRatio(2.0);
    return QIcon(pix);
}

// Draw compact, DPI-independent icons without external resources or emoji fonts.
static QIcon directorIcon(bool eye, bool visible = true, bool editable = true)
{
    QPixmap pix(48,48);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2,2);
    const char *iconColor = !eye ? "#e4e8ee" :
        editable ? (visible ? "#79e58b" : "#91b4a1") :
                   (visible ? "#858891" : "#676b74");
    QPen pen(QColor(iconColor), 1.65);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    if (eye) {
        QPainterPath outline;
        outline.moveTo(2,12);
        outline.cubicTo(7,4,17,4,22,12);
        outline.cubicTo(17,20,7,20,2,12);
        painter.drawPath(outline);
        painter.drawEllipse(QPointF(12,12),3,3);
        if (!visible) painter.drawLine(QPointF(3,3),QPointF(21,21));
    } else {
        QPainterPath layers;
        layers.moveTo(2,8); layers.lineTo(12,3); layers.lineTo(22,8);
        layers.lineTo(12,13); layers.closeSubpath();
        painter.drawPath(layers);
        painter.drawLine(QPointF(2,12),QPointF(12,17));
        painter.drawLine(QPointF(12,17),QPointF(22,12));
        painter.drawLine(QPointF(2,16),QPointF(12,21));
        painter.drawLine(QPointF(12,21),QPointF(22,16));
    }
    painter.end();
    QIcon icon;
    icon.addPixmap(pix,QIcon::Normal);
    icon.addPixmap(pix,QIcon::Disabled);
    return icon;
}

static QIcon directorPinIcon(bool pinned, bool exclusive = false)
{
    QPixmap pix(48,48);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2,2);
    QPen pen(QColor(pinned ? (exclusive ? "#f3d795" : "#b8dcff") : "#b0b4bd"),1.7);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    // Filled blue or gold head makes pinned state readable even at 16 px.
    if (pinned) painter.setBrush(QColor(exclusive ? "#dfb95f" : "#79baff"));
    else painter.setBrush(Qt::NoBrush);
    QPainterPath pin;
    pin.moveTo(8,3); pin.lineTo(16,3); pin.lineTo(15,9);
    pin.lineTo(19,13); pin.lineTo(19,15); pin.lineTo(5,15);
    pin.lineTo(5,13); pin.lineTo(9,9); pin.closeSubpath();
    painter.drawPath(pin);
    painter.drawLine(QPointF(12,15),QPointF(12,22));
    return QIcon(pix);
}

// Organizer-only icons, with a separate disabled appearance and no external assets.
enum class OrganizerAction { Up, Down, Rename, Remove };
static QIcon organizerActionIcon(OrganizerAction action, const QPalette &palette)
{
    QIcon result;
    for (bool enabled : {true, false}) {
        QPixmap pix(48,48);
        pix.fill(Qt::transparent);
        QPainter painter(&pix);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(2,2);
        QColor color=palette.color(enabled?QPalette::Active:QPalette::Disabled,QPalette::ButtonText);
        if (!enabled) color.setAlpha(qMin(color.alpha(),125));
        QPen pen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        if (action==OrganizerAction::Up || action==OrganizerAction::Down) {
            const int tip=action==OrganizerAction::Up?5:19;
            const int wings=action==OrganizerAction::Up?11:13;
            const int tail=action==OrganizerAction::Up?19:5;
            painter.drawLine(QPointF(12,tail),QPointF(12,tip));
            painter.drawLine(QPointF(6,wings),QPointF(12,tip));
            painter.drawLine(QPointF(12,tip),QPointF(18,wings));
        } else if (action==OrganizerAction::Rename) {
            QPainterPath pencil;
            pencil.moveTo(4,20); pencil.lineTo(5,14); pencil.lineTo(16,3);
            pencil.lineTo(21,8); pencil.lineTo(10,19); pencil.closeSubpath();
            painter.drawPath(pencil);
            painter.drawLine(QPointF(13.5,5.5),QPointF(18.5,10.5));
        } else {
            painter.drawLine(QPointF(4,6),QPointF(20,6));
            painter.drawLine(QPointF(9,3),QPointF(15,3));
            QPainterPath bin;
            bin.moveTo(6,6); bin.lineTo(7,21); bin.lineTo(17,21); bin.lineTo(18,6);
            painter.drawPath(bin);
            painter.drawLine(QPointF(10,10),QPointF(10,17));
            painter.drawLine(QPointF(14,10),QPointF(14,17));
        }
        painter.end();
        result.addPixmap(pix,enabled?QIcon::Normal:QIcon::Disabled);
    }
    return result;
}

static QString fitCaption(QWidget *widget, const QString &name, int available, bool bold)
{
    QFont font=widget->font();
    font.setBold(bold);
    for (int px=12; px>=9; --px) {
        font.setPixelSize(px);
        if (QFontMetrics(font).horizontalAdvance(name)<=available || px==9) break;
    }
    if (widget->font()!=font) widget->setFont(font);
    return QFontMetrics(font).elidedText(name,Qt::ElideRight,qMax(1,available));
}

// GPU renderer retained from tested V003.
class LivePreview : public QWidget
{
private:
    obs_source_t *source = nullptr;
    obs_display_t *display = nullptr;
    const bool mainOutput;
    const bool interactive;
    std::function<void(obs_source_t *)> sceneSelection;
    QPointer<QWindow> nativeWindow;
    QSize displaySize;
    bool clipped = false;
    bool syncQueued = false;
    bool renderingEnabled = true;
    // The plugin owns one Director dock. New surfaces must also honor the
    // suspension while a dock is moving/resizing.
    inline static bool geometryPaused = false;

    // Express each ancestor's clip rectangle in local coordinates. A partially
    // visible preview stays interactive; only entirely off-screen ones stop.
    QRect visibleClip() const
    {
        if (!parentWidget() || !parentWidget()->isVisible() || width()<=0 || height()<=0)
            return {};
        QRect result=rect();
        for(auto *ancestor=parentWidget();ancestor;ancestor=ancestor->parentWidget()) {
            const QPoint offset=mapTo(ancestor,QPoint(0,0));
            result=result.intersected(ancestor->rect().translated(-offset));
            if(result.isEmpty() || ancestor->isWindow()) break;
        }
        return result;
    }

    void queueSurfaceSync()
    {
        if(syncQueued) return;
        syncQueued=true;
        QTimer::singleShot(0,this,[this](){syncQueued=false;syncDisplay();});
    }

    static void renderScene(void *data, uint32_t cx, uint32_t cy)
    {
        auto *self = static_cast<LivePreview *>(data);
        if ((!self->source && !self->mainOutput) || !cx || !cy)
            return;

        uint32_t sw = 0, sh = 0;
        if (self->mainOutput) {
            obs_video_info vi = {};
            if (!obs_get_video_info(&vi))
                return;
            sw = vi.base_width;
            sh = vi.base_height;
        } else {
            sw = obs_source_get_width(self->source);
            sh = obs_source_get_height(self->source);
        }
        if (!sw || !sh)
            return;

        float scale = qMin(float(cx) / float(sw), float(cy) / float(sh));
        int w = qMax(1, int(sw * scale));
        int h = qMax(1, int(sh * scale));
        int x = (int(cx) - w) / 2;
        int y = (int(cy) - h) / 2;

        gs_viewport_push();
        gs_projection_push();
        gs_matrix_push();
        gs_matrix_identity();
        gs_set_viewport(x, y, w, h);
        gs_ortho(0.0f, float(sw), 0.0f, float(sh), -100.0f, 100.0f);
        if (self->mainOutput)
            obs_render_main_texture();
        else
            obs_source_video_render(self->source);
        gs_matrix_pop();
        gs_projection_pop();
        gs_viewport_pop();
    }

public:
    explicit LivePreview(obs_source_t *scene, QWidget *parent = nullptr,
                         bool output = false, bool clickable = true)
        : QWidget(parent), mainOutput(output), interactive(clickable)
    {
        source = scene ? obs_source_get_ref(scene) : nullptr;
        // Native parent windows are intentional: Windows must clip the OBS
        // swap chain to the tile and scroll viewport, not to the entire dock.
        setAttribute(Qt::WA_NativeWindow);
        setAttribute(Qt::WA_PaintOnScreen);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMinimumSize(1, 1);
        QSizePolicy policy(QSizePolicy::Fixed,QSizePolicy::Fixed);
        policy.setRetainSizeWhenHidden(true);
        setSizePolicy(policy);
        if (interactive)
            setCursor(Qt::PointingHandCursor);
    }

    ~LivePreview() override
    {
        destroyDisplay();
        if (nativeWindow)
            nativeWindow->removeEventFilter(this);
        if (source)
            obs_source_release(source);
    }

    QSize sizeHint() const override { return QSize(1, 1); }
    QPaintEngine *paintEngine() const override { return nullptr; }
    obs_source_t *getSource() const { return source; }

    void setSource(obs_source_t *scene)
    {
        if (mainOutput || source == scene)
            return;
        // Stop the render callback before exchanging the retained source.
        destroyDisplay();
        auto *next = scene ? obs_source_get_ref(scene) : nullptr;
        if (source)
            obs_source_release(source);
        source = next;
    }

    void setSceneSelection(std::function<void(obs_source_t *)> action)
    {
        sceneSelection=std::move(action);
    }

    void selectScene()
    {
        if(source && sceneSelection) sceneSelection(source);
    }

    void setRenderingEnabled(bool enabled)
    {
        renderingEnabled=enabled;
        if(!enabled) destroyDisplay();
    }

    static bool isGeometryPaused() { return geometryPaused; }
    static void setGeometryPaused(bool paused) { geometryPaused=paused; }
    void pauseDisplayForGeometry()
    {
        // Keep the swap chain and showing reference alive; stopping/restarting
        // a source just for layout changes may restart media or capture.
        if(display) obs_display_set_enabled(display,false);
    }
    void syncDisplay()
    {
        if(!renderingEnabled || geometryPaused) return;
        const QRect clip=visibleClip();
        // Only rectangular clipping for genuinely partially visible previews.
        // A fully visible HWND is never masked for cosmetic rounded corners.
        const QRegion visibleRegion(clip);
        if (visibleRegion.isEmpty()) {
            destroyDisplay();
            if (parentWidget() && parentWidget()->isVisible() && !isHidden()) {
                clipped=true;
                hide();
            }
            return;
        }
        // Qt forwards the mask to the native window. Preserve the full swap
        // chain dimensions so a partial clip does not stretch the image.
        const QRegion wanted = visibleRegion==QRegion(rect()) ? QRegion() : visibleRegion;
        if(mask()!=wanted) {
            if(wanted.isEmpty()) clearMask();
            else setMask(wanted);
        }
        if (clipped) { clipped=false; show(); }
        if (!isVisible() || (!source && !mainOutput)) {
            destroyDisplay();
            return;
        }
        if (width() <= 0 || height() <= 0)
            return;

        WId hwnd = winId();
        QWindow *window = windowHandle();
        if (!window)
            return;

        if (nativeWindow.data() != window) {
            destroyDisplay();
            if (nativeWindow)
                nativeWindow->removeEventFilter(this);
            nativeWindow = window;
            window->installEventFilter(this);
        }
        if (!window->isExposed()) {
            destroyDisplay();
            return;
        }

        QSize pixels(qMax(1, qRound(width() * devicePixelRatioF())),
                     qMax(1, qRound(height() * devicePixelRatioF())));
        if (!display) {
            gs_init_data info = {};
            info.window.hwnd = reinterpret_cast<void *>(hwnd);
            info.cx = uint32_t(pixels.width());
            info.cy = uint32_t(pixels.height());
            info.format = GS_BGRA;
            info.zsformat = GS_ZS_NONE;
            display = obs_display_create(&info, 0x000000);
            if (!display)
                return;
            if (source)
                obs_source_inc_showing(source);
            obs_display_add_draw_callback(display, renderScene, this);
            displaySize = pixels;
        } else if (pixels != displaySize) {
            obs_display_resize(display, uint32_t(pixels.width()),
                               uint32_t(pixels.height()));
            displaySize = pixels;
        }
        // Resume only after the final dimensions and clipping are submitted.
        if(display && !obs_display_enabled(display))
            obs_display_set_enabled(display,true);
    }

    void destroyDisplay()
    {
        if (!display)
            return;
        obs_display_remove_draw_callback(display, renderScene, this);
        obs_display_destroy(display);
        display = nullptr;
        displaySize = QSize();
        if (source)
            obs_source_dec_showing(source);
    }

protected:
    void paintEvent(QPaintEvent *) override {}

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        // Coalesce resize and move events; the dock suspends this sync during
        // interactive geometry changes and resumes it once dimensions settle.
        queueSurfaceSync();
    }

    void moveEvent(QMoveEvent *event) override
    {
        QWidget::moveEvent(event);
        queueSurfaceSync();
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        queueSurfaceSync();
        // The native child may not yet be exposed at the first event turn.
        QTimer::singleShot(35,this,[this](){syncDisplay();});
    }

    void hideEvent(QHideEvent *event) override
    {
        destroyDisplay();
        QWidget::hideEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (interactive && event->button() == Qt::LeftButton) {
            selectScene();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if(object==nativeWindow.data() && event->type()==QEvent::Expose)
            queueSurfaceSync();
        if (object == nativeWindow.data() && event->type() == QEvent::PlatformSurface) {
            auto *surfaceEvent = static_cast<QPlatformSurfaceEvent *>(event);
            if (surfaceEvent->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
                destroyDisplay();
        }
        return QWidget::eventFilter(object, event);
    }
};

// Compact scene tile. The native preview is not recreated when columns change.
// Native sibling above the OBS swap-chain, clipped to its visible parent area.
// This never participates in layout, so revealing controls cannot resize a tile.
class QuickHover : public QObject {
    QWidget *tile;
    QWidget *image;
    QWidget *bar;
    QPushButton *cut;
    QPushButton *automatic;
    QTimer timer;
    QElapsedTimer dwell;
    bool allowed=false, cutAllowed=false, autoAllowed=false;
    int lastFontPixels=0;
    std::function<void(bool)> invokeAction;

    bool pointerInside() const {
        if(!tile->isVisible() || !image->isVisible()) return false;
        const QPoint pos=QCursor::pos();
        // Native preview HWNDs can be reported as their tile ancestor by Qt.
        // Keep the original ownership check, but limit hover to the image.
        if(!image->rect().contains(image->mapFromGlobal(pos))) return false;
        QWidget *under=QApplication::widgetAt(pos);
        return under && (under==tile || tile->isAncestorOf(under));
    }
    void tick() {
        if(LivePreview::isGeometryPaused() || !allowed || !pointerInside()) {
            bar->hide(); timer.stop(); dwell.invalidate(); return;
        }
        if(!dwell.isValid()) dwell.start();
        if(dwell.elapsed()<200) return;
        QRect area(image->mapTo(tile,QPoint(0,0)),image->size());
        for(auto *a=tile;a;a=a->parentWidget()) {
            const QPoint offset=tile->mapTo(a,QPoint(0,0));
            area=area.intersected(a->rect().translated(-offset));
            if(area.isEmpty() || a->isWindow()) break;
        }
        // A 45 px 16:9 source is 80 px wide before clipping.
        // Fit both buttons into the smallest regular tile without resizing it.
        if(area.width()<26 || area.height()<16 || !image->isVisible()) {bar->hide();return;}
        const int fontPixels=area.width()<66 ? 9 : 10;
        if(lastFontPixels!=fontPixels) {
            lastFontPixels=fontPixels;
            for(auto *b:{cut,automatic}) {QFont f=b->font();f.setPixelSize(fontPixels);b->setFont(f);}
        }
        // Each button gets roughly half the clipped preview width, minus
        // the bar margins, spacing and the button's own border/padding.
        const int textWidth=qMax(0,(area.width()-3)/2-4);
        const bool fullLabels=QFontMetrics(cut->font()).horizontalAdvance(QStringLiteral("CUT"))<=textWidth &&
            QFontMetrics(automatic->font()).horizontalAdvance(QStringLiteral("AUTO"))<=textWidth;
        const QString cutLabel=fullLabels ? QStringLiteral("CUT") : QStringLiteral("C");
        const QString autoLabel=fullLabels ? QStringLiteral("AUTO") : QStringLiteral("A");
        if(cut->text()!=cutLabel) cut->setText(cutLabel);
        if(automatic->text()!=autoLabel) automatic->setText(autoLabel);
        const int h=qMin(area.width()<76 ? 20 : 26,area.height());
        const QRect geometry(area.left(),area.bottom()-h+1,area.width(),h);
        if(bar->geometry()!=geometry) bar->setGeometry(geometry);
        if(!bar->isVisible()) {bar->show();bar->raise();}
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        switch(event->type()) {
        case QEvent::ToolTip: {
            // Scene status tooltips must not obscure the quick buttons.
            auto *widget=qobject_cast<QWidget *>(object);
            if(allowed && widget && (widget==image || image->isAncestorOf(widget))) return true;
            break;
        }
        case QEvent::Enter:
            if(allowed && !timer.isActive()) {dwell.start();timer.start();}
            break;
        case QEvent::ContextMenu: {
            if(!allowed || !image->isVisible()) break;
            auto *context=static_cast<QContextMenuEvent *>(event);
            if(!image->rect().contains(image->mapFromGlobal(context->globalPos()))) break;
            auto *menu=new QMenu(tile);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            if(allowed) {
                auto *c=menu->addAction("CUT");auto *a=menu->addAction("AUTO");
                c->setEnabled(cutAllowed);a->setEnabled(autoAllowed);
                connect(c,&QAction::triggered,this,[this](){if(allowed&&cutAllowed)invokeAction(true);});
                connect(a,&QAction::triggered,this,[this](){if(allowed&&autoAllowed)invokeAction(false);});
            }
            menu->popup(context->globalPos());
            return true;
        }
        case QEvent::Hide:
            if(!tile->isVisible()) {bar->hide();timer.stop();dwell.invalidate();}
            break;
        default: break;
        }
        return false;
    }
public:
    QuickHover(QWidget *owner,QWidget *surface,std::function<void(bool)> action)
        : QObject(owner),tile(owner),image(surface),invokeAction(std::move(action)) {
        bar=new QWidget(tile);
        bar->setAttribute(Qt::WA_NativeWindow);
        bar->setObjectName("directorQuickBar");
        bar->setStyleSheet("QWidget#directorQuickBar{background:#20242c;}"
            "QPushButton{background:#414650;color:white;border:1px solid #737985;border-radius:3px;"
            "font-weight:normal;padding:0px;}"
            "QPushButton:hover{background:#526c8d;}"
            "QPushButton:disabled{background:#30333a;color:#858891;}");
        auto *row=new QHBoxLayout(bar);
        row->setContentsMargins(1,1,1,1);row->setSpacing(1);
        cut=new QPushButton("CUT",bar);automatic=new QPushButton("AUTO",bar);
        for(auto *b:{cut,automatic}) {b->setMinimumSize(0,0);b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);b->setFocusPolicy(Qt::NoFocus);b->setCursor(Qt::PointingHandCursor);row->addWidget(b,1);}
        automatic->setStyleSheet("QPushButton:enabled{background:#345b87;} QPushButton:enabled:hover{background:#4775a8;}");
        cut->setToolTip("Immediate cut");automatic->setToolTip("Run transition");
        cut->setAccessibleName("CUT");automatic->setAccessibleName("AUTO");
        connect(cut,&QPushButton::clicked,this,[this](){if(allowed&&cutAllowed)invokeAction(true);});
        connect(automatic,&QPushButton::clicked,this,[this](){if(allowed&&autoAllowed)invokeAction(false);});
        bar->hide();
        tile->installEventFilter(this);
        for(auto *w:tile->findChildren<QWidget *>()) w->installEventFilter(this);
        timer.setInterval(40);
        connect(&timer,&QTimer::timeout,this,[this](){tick();});
    }
    void setToolTips(const QString &c,const QString &a) {cut->setToolTip(c);automatic->setToolTip(a);}
    void setAvailability(bool show,bool canCut,bool canAuto) {
        allowed=show;cutAllowed=canCut;autoAllowed=canAuto;
        cut->setEnabled(canCut);automatic->setEnabled(canAuto);
        if(!allowed){bar->hide();timer.stop();dwell.invalidate();}
        else if(!timer.isActive()&&pointerInside()){dwell.start();timer.start();}
    }
};

class SceneTile : public QFrame
{
private:
    LivePreview *preview;
    QLabel *nameLabel;
    QToolButton *sourcesButton;
    QuickHover *quick=nullptr;
    QString currentState;
    TileAppearance currentAppearance=TileAppearance::Minimal;
    QString sceneName;
    bool integrated = false;
    int lastWidth = 0;
    int lastPreviewHeight = 0;

    void updateCaption()
    {
        const int available = qMax(1, lastWidth - 2*TileInset - 30 - (integrated?18:0));
        const QString label = fitCaption(nameLabel,integrated?QStringLiteral("SCENE"):sceneName,available,false);
        if(nameLabel->text()!=label) nameLabel->setText(label);
        const QString tip = integrated ? QStringLiteral("Scene: ")+sceneName+QStringLiteral("\nWhole scene composition, not an individual source.") : sceneName;
        nameLabel->setToolTip(literalNameTooltip(tip));
        preview->setToolTip(literalNameTooltip(tip));
    }

public:
    SceneTile(obs_source_t *source, const QString &name, QWidget *parent = nullptr, bool embedded=false)
        : QFrame(parent), sceneName(name), integrated(embedded)
    {
        setObjectName("directorTile");
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(TileInset,TileInset,TileInset,TileInset);
        layout->setSpacing(SceneTileSpacing);

        preview = new LivePreview(source, this, false, true);
        layout->addWidget(preview, 0, Qt::AlignHCenter);

        nameLabel = new QLabel(this);
        nameLabel->setTextFormat(Qt::PlainText);
        nameLabel->setTextInteractionFlags(Qt::NoTextInteraction);
        nameLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        nameLabel->setCursor(Qt::ArrowCursor);
        nameLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        nameLabel->setMinimumWidth(0);
        nameLabel->setFixedHeight(24);
        auto *footerRow = new QHBoxLayout();
        footerRow->setContentsMargins(0,0,0,0);
        footerRow->setSpacing(2);
        if(integrated) {
            // A neutral layers glyph, outside the native GPU surface.
            auto *symbol=new QLabel(this);
            QPixmap pix(32,32);
            pix.fill(Qt::transparent);
            {
                QPainter painter(&pix);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.scale(2,2);
                painter.setPen(QPen(QColor("#c0c4cc"),1.3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                painter.setBrush(Qt::NoBrush);
                QPainterPath layers;
                layers.moveTo(2,5); layers.lineTo(8,2); layers.lineTo(14,5); layers.lineTo(8,8); layers.closeSubpath();
                layers.moveTo(2,8.5); layers.lineTo(8,11.5); layers.lineTo(14,8.5);
                layers.moveTo(2,12); layers.lineTo(8,15); layers.lineTo(14,12);
                painter.drawPath(layers);
            }
            pix.setDevicePixelRatio(2.0);
            symbol->setPixmap(pix);
            symbol->setFixedSize(16,24);
            symbol->setAlignment(Qt::AlignCenter);
            symbol->setToolTip("Whole scene composition");
            symbol->setAccessibleName("Scene composition");
            footerRow->addWidget(symbol);
            nameLabel->setAccessibleName("SCENE");
        }
        footerRow->addWidget(nameLabel, 1);
        sourcesButton = new QToolButton(this);
        sourcesButton->setIcon(directorPinIcon(false));
        sourcesButton->setIconSize(QSize(16,16));
        sourcesButton->setFixedSize(24,24);
        sourcesButton->setStyleSheet("QToolButton{background:transparent;border:1px solid transparent;border-radius:3px;} QToolButton:hover{background:#414650;} QToolButton:checked{background:#30465d;border-color:#587da3;}");
        sourcesButton->setCheckable(true);
        sourcesButton->setToolTip("Pin or unpin sources for this scene (does not switch scene)");
        footerRow->addWidget(sourcesButton);
        layout->addLayout(footerRow);
        updateState(false, false);
    }

    obs_source_t *getSource() const { return preview->getSource(); }
    QString getName() const { return sceneName; }
    void setSceneName(const QString &name) { if(sceneName!=name) {sceneName=name;updateCaption();} }
    QToolButton *sourceToggle() const { return sourcesButton; }
    void installSelection(std::function<void(obs_source_t *)> action) {
        preview->setSceneSelection(std::move(action));
    }
    void installQuick(std::function<void(bool)> action) {
        quick=new QuickHover(this,preview,std::move(action));
        quick->setToolTips("Take this scene immediately", "Take this scene using the selected OBS transition");
    }
    void setQuickAvailability(bool show,bool cut,bool automatic) {
        if(quick) quick->setAvailability(show,cut,automatic);
    }
    void setSourceOpen(bool open) {
        const QSignalBlocker b(sourcesButton);
        if (sourcesButton->isChecked()!=open) sourcesButton->setChecked(open);
        static const QIcon on=directorPinIcon(true), off=directorPinIcon(false);
        sourcesButton->setIcon(open ? on : off);
    }
    void syncDisplay() { preview->syncDisplay(); }

    void setTileGeometry(int tileWidth, double heightPerWidth)
    {
        // The frame and layout margins share a constant three-pixel inset.
        int innerWidth = qMax(1, tileWidth - 2*TileInset);
        int imageHeight = qMax(1, qRound(innerWidth * heightPerWidth));
        if (tileWidth == lastWidth && imageHeight == lastPreviewHeight)
            return;
        lastWidth = tileWidth;
        lastPreviewHeight = imageHeight;
        setFixedWidth(tileWidth);
        preview->setFixedSize(innerWidth, imageHeight);
        setFixedHeight(imageHeight + 24 + SceneTileSpacing + 2*TileInset);
        updateCaption();
    }

    void updateState(bool program, bool previewState, TileAppearance appearance=TileAppearance::Minimal)
    {
        QString state = "READY";
        QString border = "#494c55";
        QString background = "#292c34";
        QString footer = "#373a43";
        if (program && previewState) {
            state = "PROGRAM / PREVIEW";
            border = "#ef5350";
            background = "#40282b";
            footer = "#793638";
        } else if (program) {
            state = "PROGRAM";
            border = "#ef5350";
            background = "#40282b";
            footer = "#793638";
        } else if (previewState) {
            state = "PREVIEW";
            border = "#4caf50";
            background = "#243d2b";
            footer = "#32633d";
        }
        if (currentState == state && currentAppearance==appearance)
            return;
        currentState = state;
        currentAppearance=appearance;
        if(appearance!=TileAppearance::Classic) {
            background="#292c34";
            footer="#292c34";
            border=program ? "#e66a68" : previewState ? "#79c98b" : "#494c55";
        }
        applyTileFrame(this,appearance,background,border,"#494c55",TileInset);
        nameLabel->setStyleSheet(QString("QLabel {background-color:%1; border:none; border-radius:3px; color:white; font-weight:normal; padding:2px;}")
                                      .arg(footer));
        updateCaption();
    }
};

// Two dedicated monitor surfaces; Program renders the actual main mix.
class DirectorMonitor : public QFrame
{
    LivePreview *image;
    QLabel *caption;
    QLabel *heading;
public:
    DirectorMonitor(bool program, QWidget *parent) : QFrame(parent)
    {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(3, 3, 3, 3);
        layout->setSpacing(2);
        heading = new QLabel(program ? "PROGRAM" : "PREVIEW", this);
        heading->setAlignment(Qt::AlignCenter);
        heading->setStyleSheet(program ? "background:#783234;color:white;font-weight:bold;" :
                                        "background:#285637;color:white;font-weight:bold;");
        heading->setFixedHeight(19);
        layout->addWidget(heading);
        image = new LivePreview(nullptr, this, program, false);
        image->setRenderingEnabled(false);
        layout->addWidget(image, 0, Qt::AlignHCenter);
        caption = new QLabel(this);
        caption->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        caption->setTextFormat(Qt::PlainText);
        caption->setFixedHeight(20);
        layout->addWidget(caption);
    }
    void sizeForWidth(int w, double ratio)
    {
        w = qMax(7, w);
        int iw = qMax(1, w - 6);
        int ih = qMax(1, qRound(iw * ratio));
        if(width()!=w || minimumWidth()!=w) setFixedWidth(w);
        if(image->size()!=QSize(iw,ih)) image->setFixedSize(iw,ih);
        if(height()!=ih+49 || minimumHeight()!=ih+49) setFixedHeight(ih+49);
    }
    void updateMonitor(obs_source_t *source, const QString &fallback)
    {
        const QString name = source ? QString::fromUtf8(obs_source_get_name(source)) : fallback;
        caption->setText(caption->fontMetrics().elidedText(name, Qt::ElideRight, qMax(1, width()-12)));
        caption->setToolTip(literalNameTooltip(name));
    }
    void setPreviewSource(obs_source_t *source) { image->setSource(source); }
    void setHeading(const QString &text) { heading->setText(text); }
    void syncDisplay() { image->setRenderingEnabled(true); image->syncDisplay(); }
    void stop() { image->setRenderingEnabled(false); image->setSource(nullptr); }
};

// A single size control. Setting a saved value is silent; only user clicks
// invoke the callback. Fixed width prevents the header jumping as text changes.
class DirectorSizeButtons : public QToolButton {
    int percent = 100;
    std::function<void(int)> changed;
    void cycle(bool reverse) {
        const int next = reverse ? (percent==75?150:percent==100?75:100)
                                 : (percent==75?100:percent==100?150:75);
        setValue(next);
        if(changed) changed(percent);
    }
public:
    DirectorSizeButtons(QWidget *parent, int initial, std::function<void(int)> callback)
        : QToolButton(parent), changed(std::move(callback))
    {
        setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
        setAutoRaise(false);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::PointingHandCursor);
        setToolTip("Thumbnail size: click to cycle 75%, 100%, 150%. Right-click cycles backwards.");
        setStyleSheet("QToolButton{padding:2px 4px;font-size:11px;background:#30333b;"
                      "color:#d8dce2;border:1px solid #494c55;border-radius:3px;}"
                      "QToolButton:hover{background:#414650;}"
                      "QToolButton:pressed{background:#4b505b;}");
        setFixedSize(qMax(52,fontMetrics().horizontalAdvance("150%")+14),24);
        setValue(initial);
        connect(this,&QToolButton::clicked,this,[this](){cycle(false);});
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this,&QWidget::customContextMenuRequested,this,[this](const QPoint &){cycle(true);});
    }
    int value() const { return percent; }
    void setValue(int value) {
        percent=nearestPreset(value,100);
        setText(QString::number(percent)+"%");
    }
};

// A vertical resize handle for one independent section. The mouse delta is
// measured in screen coordinates so the handle can move during the drag.
class DirectorResizeGrip : public QWidget {
    std::function<int()> readHeight;
    std::function<void(int)> setHeight;
    std::function<void()> commit;
    int startY = 0;
    int startHeight = 0;
    bool dragging = false;
    int minHeight;
    int maxHeight;
public:
    DirectorResizeGrip(QWidget *parent, std::function<int()> read,
                       std::function<void(int)> change, std::function<void()> save,
                       int minimum, int maximum)
        : QWidget(parent), readHeight(std::move(read)), setHeight(std::move(change)), commit(std::move(save)),
          minHeight(minimum), maxHeight(maximum)
    {
        setFixedHeight(10);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::SizeVerCursor);
        setAttribute(Qt::WA_StyledBackground);
        setToolTip("Drag up/down to resize this section. Double-click to reset size.");
        setStyleSheet("background:#41454f;");
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        auto *bar = new QLabel(this);
        bar->setFixedSize(38,3);
        bar->setStyleSheet("background:#989da7;border-radius:1px;");
        bar->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(bar,0,Qt::AlignCenter);
    }
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) { QWidget::mousePressEvent(e); return; }
        startY=qRound(e->globalPosition().y());
        startHeight=readHeight();
        dragging=true;
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!dragging || !(e->buttons() & Qt::LeftButton)) return;
        setHeight(qBound(minHeight,startHeight+qRound(e->globalPosition().y())-startY,maxHeight));
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(e->button()==Qt::LeftButton && dragging) { dragging=false; commit(); e->accept(); return; }
        QWidget::mouseReleaseEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if(e->button()==Qt::LeftButton) { dragging=false; setHeight(0); commit(); e->accept(); return; }
        QWidget::mouseDoubleClickEvent(e);
    }
};

// Layout data is independent of OBS scene order. UUIDs survive scene renames.
struct DirectorGroup {
    QString id;
    QString name;
    bool collapsed = false;
    QStringList scenes;
    int legacyColumns=0; // preserve old settings for rollback, not used in V013.5
};

static QString sceneKey(obs_source_t *source)
{
    return QString::fromUtf8(obs_source_get_uuid(source));
}

// V006.2: inspect existing scenes, never create or duplicate them.
// IDs identify scene items, not sources: the same camera may occur in multiple scenes.
// Exclusive membership belongs to a scene item, not the underlying shared source.
static QString exclusiveItemKey(int64_t id,const QString &uuid)
{
    return QString::number(static_cast<qlonglong>(id))+QStringLiteral(":")+uuid;
}

// Plain thumbnail click is a take (not a toggle), and only operates on
// unpinned items while Exclusive is enabled. Explicit eye/CUT/AUTO toggle.
static bool exclusiveDesired(bool visible,bool thumbnail) { return thumbnail || !visible; }
static bool exclusiveHidePeer(bool exclusive,bool targetPinned,bool show,bool peerPinned,bool peerVisible)
{
    return exclusive && !targetPinned && show && !peerPinned && peerVisible;
}

struct DirectorSourceItem {
    int64_t id;
    QString uuid;
    QString name;
    obs_source_t *source;
    bool video;
    bool visible;
};

// Follow OBS's active dependency tree, not the public scene name or a
// global activity flag. This also covers nested scenes, groups and running
// visibility transitions whose source is still contributing to the mix.
static bool activeTreeContains(obs_source_t *root, obs_source_t *target)
{
    if (!root || !target) return false;
    if (root == target) return true;
    struct Walk { obs_source_t *target; bool found; } walk{target,false};
    obs_source_enum_active_tree(root, [](obs_source_t *, obs_source_t *child, void *data) {
        auto *w=static_cast<Walk *>(data);
        if (child==w->target) w->found=true;
    }, &walk);
    return walk.found;
}

class DirectorSourceTile : public QFrame {
    LivePreview *image = nullptr;
    QLabel *placeholder = nullptr;
    QLabel *caption;
    QPushButton *visibility;
    QToolButton *exclusivePin;
    QWidget *footerWidget;
    bool exclusiveEnabled=false, exclusivePinned=false, previewPressed=false;
    QuickHover *quick=nullptr;
    QString fullName;
    bool lastVisible = false;
    bool initialized = false;
    bool lastLocked = true;
    TileAppearance lastAppearance=TileAppearance::Minimal;
    std::function<void(int64_t,const QString &,int)> perform;
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object==image || object==placeholder) {
            if(event->type()==QEvent::MouseButtonPress) {
                auto *mouse=static_cast<QMouseEvent *>(event);
                if(mouse->button()==Qt::LeftButton && exclusiveEnabled && !exclusivePinned && !lastLocked) {
                    previewPressed=true; mouse->accept(); return true;
                }
            } else if(event->type()==QEvent::MouseButtonRelease) {
                auto *mouse=static_cast<QMouseEvent *>(event);
                if(mouse->button()==Qt::LeftButton && previewPressed) {
                    previewPressed=false;
                    auto *surface=static_cast<QWidget *>(object);
                    if(exclusiveEnabled && !exclusivePinned && !lastLocked && surface->rect().contains(mouse->position().toPoint()))
                        perform(itemId,uuid,3);
                    mouse->accept(); return true;
                }
            } else if(event->type()==QEvent::Hide || event->type()==QEvent::Leave || event->type()==QEvent::UngrabMouse) {
                previewPressed=false;
            }
        }
        return QFrame::eventFilter(object,event);
    }
public:
    const int64_t itemId;
    const QString uuid;
    const bool hasVideo;
    DirectorSourceTile(const DirectorSourceItem &item, QWidget *parent,
                       std::function<void(int64_t, const QString &, int)> toggle,
                       std::function<void(int64_t,const QString &)> pinAction)
        : QFrame(parent), fullName(item.name), perform(toggle), itemId(item.id), uuid(item.uuid), hasVideo(item.video)
    {
        setObjectName("directorSourceTile");
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(TileInset,TileInset,TileInset,TileInset);
        layout->setSpacing(SourceTileSpacing);
        if (hasVideo) {
            image = new LivePreview(item.source, this, false, false);
            layout->addWidget(image, 0, Qt::AlignHCenter);
        } else {
            placeholder = new QLabel("Audio / no video", this);
            placeholder->setAlignment(Qt::AlignCenter);
            placeholder->setStyleSheet("background:#15171b;color:#9da3ad;font-size:10px;border-radius:2px;");
            layout->addWidget(placeholder, 0, Qt::AlignHCenter);
        }
        caption = new QLabel(this);
        caption->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        caption->setFixedHeight(24);
        caption->setTextFormat(Qt::PlainText);
        caption->setTextInteractionFlags(Qt::NoTextInteraction);
        caption->setCursor(Qt::ArrowCursor);
        footerWidget=new QWidget(this);
        footerWidget->setObjectName("directorSourceFooter");
        footerWidget->setAttribute(Qt::WA_StyledBackground);
        footerWidget->setFixedHeight(24);
        footerWidget->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        auto *footer=new QHBoxLayout(footerWidget);
        footer->setContentsMargins(0,0,0,0);
        footer->setSpacing(2);
        exclusivePin=new QToolButton(footerWidget);
        exclusivePin->setFixedSize(20,24);
        exclusivePin->setIconSize(QSize(15,15));
        exclusivePin->setFocusPolicy(Qt::NoFocus);
        exclusivePin->setCursor(Qt::PointingHandCursor);
        exclusivePin->setIcon(directorPinIcon(false,true));
        exclusivePin->setStyleSheet("QToolButton{background:transparent;border:0;border-radius:3px;}QToolButton:hover{background:#77705c;}");
        exclusivePin->hide();
        footer->addWidget(exclusivePin);
        footer->addWidget(caption,1);
        visibility = new QPushButton(footerWidget);
        visibility->setFixedSize(26,24);
        visibility->setIconSize(QSize(17,17));
        visibility->setCursor(Qt::PointingHandCursor);
        caption->setStyleSheet("font-weight:normal;");
        footer->addWidget(visibility);
        layout->addWidget(footerWidget);
        connect(exclusivePin,&QToolButton::clicked,this,[this,pinAction](){if(exclusiveEnabled) pinAction(itemId,uuid);});
        connect(visibility, &QPushButton::clicked, this, [this, toggle]() { toggle(itemId, uuid, 0); });
        quick=new QuickHover(this,image ? static_cast<QWidget *>(image) : static_cast<QWidget *>(placeholder),
            [this,toggle](bool cut){toggle(itemId,uuid,cut?1:2);});
        quick->setToolTips("Toggle only this source immediately", "Toggle only this source using its OBS visibility transition or temporary Fade");
        (image ? static_cast<QWidget *>(image) : static_cast<QWidget *>(placeholder))->installEventFilter(this);
        updateItem(item, false);
    }
    void setExclusiveState(bool enabled,bool pinned) {
        if(exclusiveEnabled==enabled && exclusivePinned==pinned) return;
        exclusiveEnabled=enabled; exclusivePinned=pinned; previewPressed=false;
        exclusivePin->setVisible(enabled);
        static const QIcon on=directorPinIcon(true,true), off=directorPinIcon(false,true);
        exclusivePin->setIcon(pinned?on:off);
        exclusivePin->setToolTip(pinned ? "Unpin: include this item in exclusive switching" : "Pin: keep this item's visibility independent");
        exclusivePin->setAccessibleName(pinned ? "Unpin exclusive source" : "Pin exclusive source");
        footerWidget->setStyleSheet(enabled && pinned ? "QWidget#directorSourceFooter{background:#59492e;border-radius:2px;}" : QString());
        initialized=false; // refresh eye palette and action hints on the next update
    }
    bool matchesVideoSource(obs_source_t *source) const { return !image || image->getSource()==source; }
    void sizeForHeight(int h, double ratio) {
        int w = qMax(1, qRound(h / ratio));
        int tileW = w + 2*TileInset;
        int tileH = h + 24 + SourceTileSpacing + 2*TileInset;
        if (width() != tileW || height() != tileH) setFixedSize(tileW, tileH);
        if (image && image->size() != QSize(w,h)) image->setFixedSize(w,h);
        if (placeholder && placeholder->size() != QSize(w,h)) placeholder->setFixedSize(w,h);
        QString label = fitCaption(caption,fullName,qMax(1,w-30-(exclusiveEnabled?22:0)),false);
        if (caption->text() != label) caption->setText(label);
    }
    void updateItem(const DirectorSourceItem &item, bool locked, TileAppearance appearance=TileAppearance::Minimal) {
        fullName = item.name;
        caption->setToolTip(literalNameTooltip(fullName));
        if (!initialized || lastVisible != item.visible || lastLocked != locked || lastAppearance!=appearance) {
            initialized = true;
            lastAppearance=appearance;
            lastVisible = item.visible;
            lastLocked = locked;
            visibility->setIcon(directorIcon(true,item.visible,!locked));
            visibility->setAccessibleName(item.visible ? "Hide source" : "Show source");
            // The eye shape expresses visibility; its palette also expresses editability.
            const QString border = locked
                ? (item.visible ? "#454953" : "#41444b")
                : (item.visible ? "#599c66" : "#526b5e");
            const QString buttonBg = locked
                ? (item.visible ? "#30333b" : "#292b31")
                : (item.visible ? "#23452c" : "#303e37");
            const QString hoverBg = locked ? buttonBg
                : (item.visible ? "#376346" : "#40584b");
            // In Minimal, the eye alone indicates visibility and protection.
            // Classic and Strip retain their deliberately colored indicators.
            const QString frameAccent=appearance==TileAppearance::Minimal ? "#494c55" :
                appearance==TileAppearance::Classic ? border :
                locked ? "#454953" : item.visible ? "#79c98b" : "#526b5e";
            applyTileFrame(this,appearance,"#292c34",frameAccent,"#494c55",TileInset);
            visibility->setStyleSheet(QString(
                "QPushButton{background:%1;border:1px solid %2;border-radius:3px;padding:1px;}"
                "QPushButton:hover{background:%3;}"
                "QPushButton:disabled{background:%1;border:1px solid %2;}")
                .arg(exclusiveEnabled && exclusivePinned ? QStringLiteral("#59492e") : appearance==TileAppearance::Classic ? buttonBg : QStringLiteral("#292c34"),
                     exclusiveEnabled && exclusivePinned ? QStringLiteral("#59492e") : appearance==TileAppearance::Classic ? border : QStringLiteral("#292c34"),
                     hoverBg));
        }
        visibility->setEnabled(!locked);
        if(quick) {
            const bool supported=!obs_source_is_group(item.source);
            // A protected tile may still reveal its controls, but cannot take
            // an action. The existing runtime guard remains authoritative.
            quick->setAvailability(supported,supported && !locked,supported && !locked && hasVideo);
            if(locked) quick->setToolTips("Protected live scene or transition", "Protected live scene or transition");
            else if(exclusiveEnabled && !exclusivePinned) quick->setToolTips("Exclusive CUT: show this item and hide other unpinned items, or hide this item", "Exclusive AUTO: switch unpinned items using visibility transitions");
            else quick->setToolTips("Toggle only this source immediately", "Toggle only this source using its OBS visibility transition or temporary Fade");
        }
        auto *surface=image ? static_cast<QWidget *>(image) : static_cast<QWidget *>(placeholder);
        surface->setCursor(exclusiveEnabled && !exclusivePinned && !locked ? Qt::PointingHandCursor : Qt::ArrowCursor);
        visibility->setCursor(locked ? Qt::ArrowCursor : Qt::PointingHandCursor);
        visibility->setToolTip(locked ? "Protected live scene or transition" : (item.visible ? "Hide this scene item" : exclusiveEnabled && !exclusivePinned ? "Show this item; hide other unpinned items in this scene" : "Show this scene item"));
    }
    void syncDisplay() {
        if (image) image->syncDisplay();
    }
};

class DirectorSourcePanel : public QFrame {
    obs_source_t *sceneSource;
    QLabel *heading;
    QWidget *content = nullptr;
    QWidget *tileArea = nullptr;
    QBoxLayout *tileAreaLayout = nullptr;
    SceneTile *integratedTile = nullptr;
    QFrame *sceneSeparator = nullptr;
    std::function<void(obs_source_t *)> selectSceneAction;
    std::function<void(obs_source_t *,bool)> quickSceneAction;
    std::function<void(bool)> pinPanelAction;
    QToolButton *pinButton;
    bool pinned = false;
    bool following = false;
    QString panelVisualKey;
    int desiredHeight = SourceBaseHeight;
    TileAppearance tileAppearance=TileAppearance::Minimal;
    std::function<int()> availableWidth;
    QGridLayout *row;
    int layoutColumns=0;
    QLabel *emptyLabel;
    QList<DirectorSourceTile *> items;
    std::function<bool(obs_source_t *)> locked;
    std::function<void(obs_source_t *,int64_t,const QString &,int)> performToggle;
    std::function<void(obs_source_t *,int64_t,const QString &)> performPin;
    bool exclusiveEnabled=false;
    QStringList exclusivePins;
    bool resizeQueued = false;
    void queueResize() {
        if (resizeQueued) return;
        resizeQueued = true;
        QTimer::singleShot(0,this,[this](){resizeQueued=false;resizeTiles();});
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        if (content) queueResize();
    }
public:
    DirectorSourcePanel(obs_source_t *source, QWidget *parent,
                        std::function<bool(obs_source_t *)> guard,
                        std::function<void(bool)> pin, std::function<int()> widthGetter,
                        std::function<void(obs_source_t *,int64_t,const QString &,int)> toggleAction,
                        std::function<void(obs_source_t *,int64_t,const QString &)> pinAction,
                        std::function<void(obs_source_t *)> selectAction,
                        std::function<void(obs_source_t *,bool)> takeAction)
        : QFrame(parent), sceneSource(obs_source_get_ref(source)),
          selectSceneAction(std::move(selectAction)),quickSceneAction(std::move(takeAction)),pinPanelAction(pin),
          availableWidth(std::move(widthGetter)), locked(std::move(guard)),
          performToggle(std::move(toggleAction)),performPin(std::move(pinAction))
    {
        setObjectName("directorSourcePanel");
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        setMinimumWidth(0);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(2,2,2,2);
        layout->setSpacing(2);
        auto *header = new QHBoxLayout();
        heading = new QLabel(this);
        heading->setTextFormat(Qt::PlainText);
        heading->setTextInteractionFlags(Qt::NoTextInteraction);
        heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        heading->setFixedHeight(24);
        heading->setStyleSheet("font-weight:normal;padding:3px;");
        header->addWidget(heading,1);
        pinButton = new QToolButton(this);
        pinButton->setCheckable(true);
        pinButton->setIcon(directorPinIcon(false));
        pinButton->setToolTip("Pin or unpin this source panel");
        pinButton->setFixedSize(24,24);
        pinButton->setIconSize(QSize(16,16));
        pinButton->setStyleSheet("QToolButton{background:transparent;border:1px solid transparent;border-radius:3px;} QToolButton:hover{background:#414650;} QToolButton:checked{background:#30465d;border-color:#587da3;}");
        header->addWidget(pinButton);
        layout->addLayout(header);
        connect(pinButton,&QToolButton::toggled,this,[pin](bool on){pin(on);});
        tileArea = new QWidget(this);
        tileArea->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        tileAreaLayout = new QHBoxLayout(tileArea);
        tileAreaLayout->setContentsMargins(0,0,0,0);
        tileAreaLayout->setSpacing(5);
        sceneSeparator = new QFrame(tileArea);
        sceneSeparator->setStyleSheet("background:#555962;border:none;");
        sceneSeparator->hide();
        tileAreaLayout->addWidget(sceneSeparator,0,Qt::AlignTop|Qt::AlignLeft);
        content = new QWidget(tileArea);
        content->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        row = new QGridLayout(content);
        row->setContentsMargins(2,2,2,2);
        row->setSpacing(5);
        row->setSizeConstraint(QLayout::SetMinimumSize);
        row->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        emptyLabel = new QLabel("No sources", content);
        row->addWidget(emptyLabel,0,0);
        tileAreaLayout->addWidget(content,1);
        layout->addWidget(tileArea);
    }
    ~DirectorSourcePanel() override {
        setIntegratedScene(false);
        clearItems();
        obs_source_release(sceneSource);
    }
    obs_source_t *getScene() const { return sceneSource; }
    void setIntegratedScene(bool enabled) {
        if(enabled==bool(integratedTile)) return;
        if(enabled) {
            integratedTile=new SceneTile(sceneSource,QString::fromUtf8(obs_source_get_name(sceneSource)),tileArea,true);
            integratedTile->installSelection(selectSceneAction);
            integratedTile->installQuick([this](bool cut){quickSceneAction(sceneSource,cut);});
            connect(integratedTile->sourceToggle(),&QToolButton::toggled,this,[this](bool on){pinPanelAction(on);});
            integratedTile->setSourceOpen(pinned);
            tileAreaLayout->insertWidget(0,integratedTile,0,Qt::AlignTop|Qt::AlignLeft);
            integratedTile->show();
        } else {
            tileAreaLayout->removeWidget(integratedTile);
            delete integratedTile;
            integratedTile=nullptr;
            sceneSeparator->hide();
            tileAreaLayout->setDirection(QBoxLayout::LeftToRight);
            tileAreaLayout->setContentsMargins(0,0,0,0);
        }
        layoutColumns=0;
    }
    void updateIntegratedState(bool studio,bool isProgram,bool isPreview,bool canCut,bool canAuto) {
        if(!integratedTile) return;
        integratedTile->setSceneName(QString::fromUtf8(obs_source_get_name(sceneSource)));
        integratedTile->setSourceOpen(pinned);
        integratedTile->updateState(isProgram,isPreview,tileAppearance);
        integratedTile->setQuickAvailability(studio || !isProgram,canCut,canAuto);
    }
    void setPanelState(bool isPinned,bool isFollowing,bool isProgram,bool isPreview,int size,TileAppearance appearance) {
        pinned=isPinned; following=isFollowing; desiredHeight=size; tileAppearance=appearance;
        // Panel type and tally are independent. Same border width in every state.
        const QString bg=following && !pinned ? "#293440" : "#25272c";
        const QString border=isProgram ? "#e66a68" : isPreview ? "#79c98b" : "#494c55";
        const QString top=isProgram && isPreview ? "#79c98b" : border;
        const QString visualKey=bg+border+top;
        if(panelVisualKey!=visualKey) {
            panelVisualKey=visualKey;
            setStyleSheet(QString("QFrame#directorSourcePanel{background-color:%1;"
                                  "border:1px solid %2;border-top:1px solid %3;border-radius:4px;}")
                          .arg(bg,border,top));
        }
        const QSignalBlocker blocker(pinButton);
        pinButton->setChecked(pinned);
        static const QIcon on=directorPinIcon(true), off=directorPinIcon(false);
        pinButton->setIcon(pinned?on:off);
    }
    void clearItems() {
        for (auto *tile : items) { row->removeWidget(tile); delete tile; }
        items.clear();
        layoutColumns=0;
    }
    void toggleItem(int64_t id, const QString &uuid,int mode) {
        if (locked(sceneSource)) return;
        performToggle(sceneSource,id,uuid,mode);
        QTimer::singleShot(0,this,[this](){refresh();});
    }
    void setExclusiveState(bool enabled,const QStringList &pins) { exclusiveEnabled=enabled; exclusivePins=pins; }
    void refresh(bool sync=true) {
        auto *scene = obs_scene_from_source(sceneSource);
        QList<DirectorSourceItem> snapshot;
        if (scene) obs_scene_enum_items(scene, [](obs_scene_t *,obs_sceneitem_t *item,void *data) {
            auto *list = static_cast<QList<DirectorSourceItem> *>(data);
            auto *s = obs_sceneitem_get_source(item);
            if (!s) return true;
            auto *ref = obs_source_get_ref(s);
            if (!ref) return true;
            list->prepend(DirectorSourceItem{obs_sceneitem_get_id(item),sceneKey(ref),
                QString::fromUtf8(obs_source_get_name(ref)),ref,
                (obs_source_get_output_flags(ref) & OBS_SOURCE_VIDEO) != 0,obs_sceneitem_visible(item)});
            return true;
        },&snapshot);
        bool rebuild = snapshot.size() != items.size();
        if (!rebuild) for (qsizetype i=0;i<snapshot.size();++i) {
            const auto &s=snapshot.at(i); auto *t=items.at(i);
            if (s.id!=t->itemId || s.uuid!=t->uuid || s.video!=t->hasVideo || !t->matchesVideoSource(s.source)) {rebuild=true;break;}
        }
        if (rebuild) {
            clearItems();
            for (const auto &s:snapshot) {
                auto *tile=new DirectorSourceTile(s,content,
                    [this](int64_t id,const QString &uuid,int mode){toggleItem(id,uuid,mode);},
                    [this](int64_t id,const QString &uuid){performPin(sceneSource,id,uuid);});
                items.append(tile);
            }
        }
        emptyLabel->setVisible(items.isEmpty());
        bool protect=locked(sceneSource);
        QString label=QString::fromUtf8(obs_source_get_name(sceneSource));
        heading->setText(label);
        heading->setToolTip(literalNameTooltip(label));
        for (qsizetype i=0;i<snapshot.size();++i) {
            items.at(i)->setExclusiveState(exclusiveEnabled,exclusivePins.contains(exclusiveItemKey(snapshot.at(i).id,snapshot.at(i).uuid)));
            items.at(i)->updateItem(snapshot.at(i),protect,tileAppearance);
            obs_source_release(snapshot.at(i).source);
        }
        resizeTiles(false,sync);
    }
    void setPreviewHeight(int size) { desiredHeight=size; }
    void resizeTiles(bool force=false,bool sync=true) {
        // Existing panels wait for the throttled geometry pass. Newly created
        // items still get a layout immediately (no live display while paused).
        if(LivePreview::isGeometryPaused() && !force && layoutColumns!=0) return;
        // Keep the chosen height independent of viewport height. Wrap to
        // another row whenever the available width requires it.
        const int h=desiredHeight;
        double ratio=9.0/16.0;
        obs_video_info vi={};
        if(obs_get_video_info(&vi)&&vi.base_width&&vi.base_height) ratio=double(vi.base_height)/vi.base_width;
        const int available=qMax(1,availableWidth()-12);
        const int tileWidth=qMax(1,qRound(h/ratio))+2*TileInset;
        int sourceAvailable=available;
        if(integratedTile) {
            const int sceneHeight=qRound(double(h)*SceneBaseHeight/SourceBaseHeight);
            const int sceneWidth=qMax(1,qRound(sceneHeight/ratio))+2*TileInset;
            integratedTile->setTileGeometry(sceneWidth,ratio);
            // Scene is a separate column, not an OBS scene item. The source
            // grid keeps its existing fixed-size wrapping. On narrow docks
            // stack the two sections rather than squeezing the source tiles.
            const int gap=tileAreaLayout->spacing();
            const int reserved=sceneWidth+2*gap+1+2; // divider and left inset
            const bool sideBySide=available>=reserved+tileWidth;
            const auto direction=sideBySide?QBoxLayout::LeftToRight:QBoxLayout::TopToBottom;
            if(tileAreaLayout->direction()!=direction) tileAreaLayout->setDirection(direction);
            if(tileAreaLayout->contentsMargins()!=QMargins(2,2,0,0)) tileAreaLayout->setContentsMargins(2,2,0,0);
            const QSize dividerSize=sideBySide ? QSize(1,integratedTile->height()) : QSize(qMin(sceneWidth,available),1);
            if(sceneSeparator->size()!=dividerSize) sceneSeparator->setFixedSize(dividerSize);
            sceneSeparator->setVisible(!items.isEmpty());
            if(sideBySide) sourceAvailable=qMax(1,available-reserved);
            else sourceAvailable=qMax(1,available-2);
        }
        const int columns=qMax(1,(sourceAvailable+5)/(tileWidth+5));
        if(layoutColumns!=columns) {
            for(auto *tile:items) row->removeWidget(tile);
            for(qsizetype i=0;i<items.size();++i) {
                auto *tile=items.at(i);
                row->addWidget(tile,int(i/columns),int(i%columns),Qt::AlignTop|Qt::AlignLeft);
                tile->show();
            }
            layoutColumns=columns;
        }
        for(auto *tile:items) tile->sizeForHeight(h,ratio);
        row->activate();
        content->updateGeometry();
        tileAreaLayout->activate();
        tileArea->updateGeometry();
        updateGeometry();
        if(sync) syncDisplays();
    }
    void syncDisplays() {
        if(integratedTile) integratedTile->syncDisplay();
        for(auto *tile:items) tile->syncDisplay();
    }
};

static constexpr int IdRole = Qt::UserRole;
static constexpr int LegacyColumnsRole = Qt::UserRole + 1;
static constexpr int CollapsedRole = Qt::UserRole + 2;

// Drag scene rows only within their own group. Dropping on its header
// appends; dropping on a sibling inserts before/after that sibling.
class OrganizerTree : public QTreeWidget
{
public:
    explicit OrganizerTree(QWidget *parent) : QTreeWidget(parent)
    {
        setSelectionMode(QAbstractItemView::SingleSelection);
        setDragDropMode(QAbstractItemView::InternalMove);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
        setDragEnabled(true);
        setAcceptDrops(true);
        viewport()->setAcceptDrops(true);
    }
protected:
    void startDrag(Qt::DropActions) override
    {
        if (!currentItem() || !currentItem()->isSelected() || !currentItem()->parent()) return;
        // Own the drag so the QAbstractItemView will not auto-remove the source row.
        auto *mime = new QMimeData();
        mime->setData("application/x-director-scene", QByteArray("scene"));
        auto *drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::MoveAction, Qt::MoveAction);
    }
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->source() == this && event->mimeData()->hasFormat("application/x-director-scene"))
            event->acceptProposedAction();
        else event->ignore();
    }
    void dragMoveEvent(QDragMoveEvent *event) override
    {
        auto *source=currentItem();
        auto *target=itemAt(event->position().toPoint());
        if (event->source()==this && source && source->parent() && target &&
            source->parent()==(target->parent()?target->parent():target))
            event->acceptProposedAction();
        else event->ignore();
    }
    void dropEvent(QDropEvent *event) override
    {
        auto *source = currentItem();
        auto *target = itemAt(event->position().toPoint());
        if (event->source() != this || !source || !source->parent() || !target || source == target) {
            event->ignore();
            return;
        }
        auto *oldGroup = source->parent();
        auto *newGroup = target->parent() ? target->parent() : target;
        // Memberships are independent. Dragging only changes order within
        // a group; the checkbox list adds/removes references explicitly.
        if (oldGroup != newGroup) { event->ignore(); return; }
        int index = newGroup->childCount();
        if (target->parent()) {
            index = newGroup->indexOfChild(target);
            if (event->position().toPoint().y() > visualItemRect(target).center().y())
                ++index;
        }
        int oldIndex = oldGroup->indexOfChild(source);
        if (oldGroup == newGroup && oldIndex < index)
            --index;
        oldGroup->takeChild(oldIndex);
        newGroup->insertChild(qBound(0, index, newGroup->childCount()), source);
        newGroup->setExpanded(true);
        setCurrentItem(source,0,QItemSelectionModel::ClearAndSelect);
        event->acceptProposedAction();
    }
};

class DirectorDock : public QWidget
{
private:
    QVBoxLayout *sceneGrid;
    QVBoxLayout *sourceRows;
    QWidget *sourceRowsContainer;
    QCheckBox *autoFollow;
    QWidget *autoFollowControls;
    QLabel *autoFollowInfo;
    DirectorSizeButtons *sourceSize;
    QStringList pinnedScenes;
    QString followedScene;
    QWidget *sourceArea;
    QCheckBox *protectSources;
    QCheckBox *exclusiveSources;
    QCheckBox *sceneTileBox;
    QVariantMap exclusivePinsByScene;
    QWidget *sourceHeader;
    QLabel *sourcesTitle;
    QGridLayout *sourceHeaderLayout;
    int sourceHeaderMode = -1;

    // OBS stores the live swap flag internally; its saved user configuration
    // is not a reliable live status. Explain both cases without guessing.
    void updateAutoFollowHint(bool studio) {
        const bool showInfo=studio && autoFollow->isChecked();
        if(autoFollowInfo->isHidden()==!showInfo) return;
        autoFollowInfo->setVisible(showInfo);
        autoFollow->setToolTip(showInfo ? autoFollowInfo->toolTip() :
            QStringLiteral("Follow Preview in Studio Mode; Program in Direct Mode."));
        layoutSourceHeader();
    }

    // Reflow using the viewport width, not the content width (which may be
    // enlarged by a fixed-size tile). Never hide a checkbox at narrow widths.
    void layoutSourceHeader() {
        const int available=qMax(1,scrollArea->viewport()->width()-6);
        const int titleWidth=sourcesTitle->sizeHint().width();
        const int followWidth=autoFollowControls->sizeHint().width();
        const int protectWidth=protectSources->sizeHint().width();
        const int exclusiveWidth=exclusiveSources->sizeHint().width();
        const int sceneWidth=sceneTileBox->sizeHint().width();
        const int sizeWidth=sourceSize->width();
        const int medium=followWidth+protectWidth+exclusiveWidth+sceneWidth+sizeWidth+30;
        const int wide=titleWidth+medium+6;
        const int compact=qMax(qMax(followWidth+sceneWidth,protectWidth+exclusiveWidth),titleWidth+sizeWidth)+24;
        const int mode=available>=wide?0:available>=medium?1:available>=compact?2:3;
        if(mode==sourceHeaderMode) return;
        sourceHeaderMode=mode;
        for(QWidget *widget : {static_cast<QWidget *>(sourcesTitle),autoFollowControls,
                               static_cast<QWidget *>(protectSources),static_cast<QWidget *>(exclusiveSources),
                               static_cast<QWidget *>(sceneTileBox),static_cast<QWidget *>(sourceSize)})
            sourceHeaderLayout->removeWidget(widget);
        if(mode<=1) {
            const int line=mode==0?0:1;
            const int offset=mode==0?1:0;
            if(mode==0) sourceHeaderLayout->addWidget(sourcesTitle,0,0,Qt::AlignVCenter);
            else sourceHeaderLayout->addWidget(sourcesTitle,0,0,1,6,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(autoFollowControls,line,offset,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(protectSources,line,offset+1,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(exclusiveSources,line,offset+2,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(sceneTileBox,line,offset+3,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(sourceSize,line,offset+4,Qt::AlignRight|Qt::AlignVCenter);
        } else {
            sourceHeaderLayout->addWidget(sourcesTitle,0,0,1,5,Qt::AlignVCenter);
            sourceHeaderLayout->addWidget(sourceSize,0,5,Qt::AlignRight|Qt::AlignVCenter);
            if(mode==2) {
                sourceHeaderLayout->addWidget(autoFollowControls,1,0,1,3,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(sceneTileBox,1,3,1,3,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(protectSources,2,0,1,3,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(exclusiveSources,2,3,1,3,Qt::AlignVCenter);
            } else {
                sourceHeaderLayout->addWidget(autoFollowControls,1,0,1,6,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(protectSources,2,0,1,6,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(exclusiveSources,3,0,1,6,Qt::AlignVCenter);
                sourceHeaderLayout->addWidget(sceneTileBox,4,0,1,6,Qt::AlignVCenter);
            }
        }
        sourceHeaderLayout->activate();
    }

    QHash<QString, DirectorSourcePanel *> sourcePanels;
    // Retain at most two recently followed panels, with their GPU surfaces
    // destroyed by hideEvent. No invisible video rendering or showing refs.
    QHash<QString, DirectorSourcePanel *> cachedPanels;
    QStringList cachedOrder;
    TileAppearance tileAppearance=TileAppearance::Minimal;

    // Protection is armed by the user, but only engages for a running output.
    // Recording paused still counts as a recording session. Replay Buffer also
    // captures the mix, so treat it like recording.
    static bool protectedOutputActive() {
        return obs_frontend_recording_active() || obs_frontend_streaming_active() ||
               obs_frontend_replay_buffer_active() || obs_frontend_virtualcam_active();
    }
    static bool virtualCameraUsesOtherMix() {
        if(!obs_frontend_virtualcam_active()) return false;
        auto *output=obs_frontend_get_virtualcam_output();
        if(!output) return true;
        auto *video=obs_output_video(output);
        const bool other=!video || video!=obs_get_video();
        obs_output_release(output);
        return other;
    }
    bool protectionEngaged=false;
    void updateProtectionIndicator() {
        const bool engaged=active && protectSources->isChecked() && protectedOutputActive();
        if(engaged==protectionEngaged) return;
        protectionEngaged=engaged;
        protectSources->setStyleSheet(engaged ? QStringLiteral("QCheckBox{color:#e6b45e;}") : QString());
        protectSources->setToolTip(engaged
            ? "Protection active: Director blocks its source visibility actions affecting Program while an output runs. A separate virtual camera mix is locked conservatively. Native OBS, scripts and other plugins are not controlled. Scene takes remain available."
            : "When checked, protect Program from Director source visibility actions during recording, streaming, Replay Buffer or Virtual Camera. Offline preparation stays editable. Native OBS, scripts and other plugins are not controlled. Scene takes remain available.");
    }
    bool sourceLocked(obs_source_t *scene) const {
        // Keep the existing transition collision guard even when protection is off.
        if(!active || takePending || outputBusy() || !scene || currentCollectionKey()!=collectionKey) return true;
        if(!protectSources->isChecked() || !protectedOutputActive()) return false;
        // Alternate virtual camera modes use an auxiliary view. The frontend
        // exposes its output, not the view's source graph. Fail closed rather
        // than assume a Preview or a pinned scene cannot be on that output.
        if(virtualCameraUsesOtherMix()) return true;
        // Channel 0 is the main Program mix. In Studio Mode it may render a
        // private duplicated scene distinct from the public Program pointer.
        auto *output=obs_get_output_source(0);
        if(!output) return true;
        auto *actual=obs_source_get_type(output)==OBS_SOURCE_TYPE_TRANSITION
            ? obs_transition_get_active_source(output) : obs_source_get_ref(output);
        // If OBS cannot identify the live scene, leave the guard engaged.
        bool locked=true;
        if(actual && obs_scene_from_source(actual)) {
            locked=activeTreeContains(actual,scene);
            // Include the transition tree too, e.g. the initial/final frame of
            // an external transition, where its clock can be exactly 0 or 1.
            if(!locked && output!=actual) locked=activeTreeContains(output,scene);
        }
        if(actual) obs_source_release(actual);
        obs_source_release(output);
        return locked;
    }
    void saveSourcePreferences() {
        if(collectionKey.isEmpty()) return;
        DirectorSettings saved;
        saved.setValue(collectionKey+"/pinnedSources",pinnedScenes);
        saved.setValue(collectionKey+"/autoFollowSources",autoFollow->isChecked());
        saved.setValue(collectionKey+"/sourceScale",sourceSize->value());
        saved.setValue(collectionKey+"/exclusiveSources",exclusiveSources->isChecked());
        saved.setValue(collectionKey+"/integratedSceneTile",sceneTileBox->isChecked());
        saved.setValue(collectionKey+"/exclusivePinsV1",exclusivePinsByScene);
    }
    void toggleExclusivePin(obs_source_t *sceneSource,int64_t id,const QString &uuid) {
        if(!active || !exclusiveSources->isChecked() || !sceneSource) return;
        auto *scene=obs_scene_from_source(sceneSource);
        if(!scene) return;
        struct Match {int64_t id; QString uuid; bool found=false;} match{id,uuid};
        obs_scene_enum_items(scene,[](obs_scene_t *,obs_sceneitem_t *item,void *data){
            auto *m=static_cast<Match *>(data);
            auto *source=obs_sceneitem_get_source(item);
            if(source && obs_sceneitem_get_id(item)==m->id && sceneKey(source)==m->uuid) {m->found=true;return false;}
            return true;
        },&match);
        if(!match.found) return;
        const QString sceneId=sceneKey(sceneSource), key=exclusiveItemKey(id,uuid);
        auto pins=exclusivePinsByScene.value(sceneId).toStringList();
        if(pins.contains(key)) pins.removeAll(key); else pins.append(key);
        if(pins.isEmpty()) exclusivePinsByScene.remove(sceneId); else exclusivePinsByScene.insert(sceneId,pins);
        saveSourcePreferences();
        // Refresh only this panel. Never change OBS visibility when pinning.
        const QString collection=collectionKey;
        QTimer::singleShot(0,this,[this,sceneId,collection](){
            if(!active || collection!=collectionKey) return;
            if(auto *panel=sourcePanels.value(sceneId,nullptr)) {
                panel->setExclusiveState(exclusiveSources->isChecked(),exclusivePinsByScene.value(sceneId).toStringList());
                panel->refresh();
            }
        });
    }
    void closeSourcePanel(const QString &id) {
        auto *panel = sourcePanels.take(id);
        if (panel) { sourceRows->removeWidget(panel); delete panel; }
    }
    void deleteCachedPanel(QString id) {
        cachedOrder.removeAll(id);
        delete cachedPanels.take(id);
    }
    void parkSourcePanel(const QString &id) {
        auto *panel=sourcePanels.take(id);
        if(!panel) return;
        sourceRows->removeWidget(panel);
        panel->hide();
        deleteCachedPanel(id);
        cachedPanels.insert(id,panel);
        cachedOrder.append(id);
    }
    void clearSourcePanels() {
        const auto ids=sourcePanels.keys();
        for (const auto &id:ids) closeSourcePanel(id);
        for(const auto &id:cachedPanels.keys()) deleteCachedPanel(id);
        followedScene.clear();
    }
    void toggleSourcePanel(obs_source_t *source, bool open) {
        if (!active || !source) return;
        const QString id=sceneKey(source);
        if(open && !pinnedScenes.contains(id)) pinnedScenes.append(id);
        if(!open) pinnedScenes.removeAll(id);
        saveSourcePreferences();
        refreshSourcePanels();
    }
    void refreshSourcePanels() {
        if(!active) return;
        updateProtectionIndicator();
        QHash<QString,obs_source_t *> current;
        for(const auto &entry:sceneCatalog) current.insert(sceneKey(entry.source),entry.source);
        // Filter for display only. An incomplete native catalog is not proof
        // that a saved pin was deleted. Never persist this filtered list.
        QStringList validPins;
        for(const auto &id:pinnedScenes) if(current.contains(id) && !validPins.contains(id)) validPins.append(id);
        const QString previousFollow=followedScene;
        followedScene.clear();
        const bool studio=obs_frontend_preview_program_mode_active();
        updateAutoFollowHint(studio);
        auto *program=obs_frontend_get_current_scene();
        auto *preview=studio ? obs_frontend_get_current_preview_scene() : nullptr;
        const QString programId=program ? sceneKey(program) : QString();
        const QString previewId=preview ? sceneKey(preview) : QString();
        if(program) obs_source_release(program);
        if(preview) obs_source_release(preview);
        const QString selectedId=studio ? previewId : programId;
        if(autoFollow->isChecked() && current.contains(selectedId)) followedScene=selectedId;
        QStringList wanted;
        // Auto occupies the first row only for an unpinned scene. Pinned
        // order is always the persisted insertion order, never tally order.
        if(!followedScene.isEmpty() && !pinnedScenes.contains(followedScene)) wanted.append(followedScene);
        wanted.append(validPins);
        for(const auto &id:cachedPanels.keys()) {
            auto *source=current.value(id,nullptr);
            if(!autoFollow->isChecked() || !source || cachedPanels.value(id)->getScene()!=source)
                deleteCachedPanel(id);
        }
        const auto ids=sourcePanels.keys();
        for(const auto &id:ids) {
            auto *source=current.value(id,nullptr);
            if(!source || sourcePanels.value(id)->getScene()!=source) closeSourcePanel(id);
            else if(!wanted.contains(id)) {
                if(id==previousFollow && !followedScene.isEmpty()) parkSourcePanel(id);
                else closeSourcePanel(id);
            }
        }
        sourceRowsContainer->setVisible(!wanted.isEmpty());
        for(qsizetype i=0;i<wanted.size();++i) {
            const QString id=wanted.at(i);
            auto *panel=sourcePanels.value(id,nullptr);
            if(!panel) {
                panel=cachedPanels.take(id);
                cachedOrder.removeAll(id);
                if(panel) sourcePanels.insert(id,panel);
            }
            if(!panel) {
                auto *source=current.value(id);
                panel=new DirectorSourcePanel(source,sourceRowsContainer,
                    [this](obs_source_t *scene){return sourceLocked(scene);},
                    [this,id](bool pin){
                        const QString collection=collectionKey;
                        QTimer::singleShot(0,this,[this,id,pin,collection](){
                            if(!active || collection!=collectionKey) return;
                            for(const auto &entry:sceneCatalog) if(sceneKey(entry.source)==id) {toggleSourcePanel(entry.source,pin);break;}
                        });
                    }, [this](){return qMax(1,scrollArea->viewport()->width()-16);},
                    [this](obs_source_t *scene,int64_t id,const QString &uuid,int mode){quickSource(scene,id,uuid,mode);},
                    [this](obs_source_t *scene,int64_t id,const QString &uuid){toggleExclusivePin(scene,id,uuid);},
                    [this](obs_source_t *scene){selectSceneSafely(scene);},
                    [this](obs_source_t *scene,bool cut){quickScene(scene,cut);});
                sourcePanels.insert(id,panel);
            }
            if(sourceRows->indexOf(panel)!=int(i)) {
                sourceRows->removeWidget(panel);
                sourceRows->insertWidget(int(i),panel);
            }
            panel->setPanelState(pinnedScenes.contains(id),id==followedScene,id==programId,studio && id==previewId,
                                 presetHeight(sourceSize->value(),SourceBaseHeight),tileAppearance);
            panel->setIntegratedScene(sceneTileBox->isChecked());
            panel->updateIntegratedState(studio,id==programId,studio && id==previewId,
                                         cutButton->isEnabled(),autoButton->isEnabled());
            panel->setExclusiveState(exclusiveSources->isChecked(),exclusivePinsByScene.value(id).toStringList());
            panel->refresh(false);
            if(panel->isHidden()) panel->show();
        }
        while(cachedOrder.size()>2) deleteCachedPanel(cachedOrder.first());
        for(auto *tile:tiles) tile->setSourceOpen(pinnedScenes.contains(sceneKey(tile->getSource())));
        sourceRows->activate();
        sourceArea->updateGeometry();
        if(scrollArea->widget() && scrollArea->widget()->layout())
            scrollArea->widget()->layout()->activate();
        for(const auto &id:wanted) sourcePanels.value(id)->syncDisplays();
    }
    QPushButton *organizeButton;
    QList<DirectorGroup> groups;
    bool initialGroupPopulation = false;
    bool migrateGroupLayout = false;
    QString collectionKey;
    bool missingMembershipReported = false;
    QHash<QString,QToolButton *> groupHeaders;
    QHash<QString,DirectorSizeButtons *> groupSizeButtons;
    QHash<QString,int> groupScales;
    DirectorResizeGrip *monitorGrip = nullptr;
    int monitorHeight = 0; // 0 = automatic
    int actualMonitorHeight = 100;
    QString layoutSignature;
    bool groupingDirty = true;
    bool organizerOpen = false;
    int visibleCount = 0;
    QScrollArea *scrollArea;
    QLabel *statusLabel;
    QTimer *refreshTimer;
    QCheckBox *studioBox;
    QCheckBox *monitorsBox;
    QWidget *monitorPanel;
    QWidget *centralControls;
    QCheckBox *transitionsBox;
    QWidget *takePanel;
    DirectorMonitor *previewMonitor;
    DirectorMonitor *programMonitor;
    QPushButton *cutButton;
    QPushButton *autoButton;
    QComboBox *transitionBox;
    QSpinBox *durationBox;
    QLabel *controlMessage;
    QStringList transitionNames;
    obs_source_t *restoreTransition = nullptr;
    obs_source_t *temporaryCut = nullptr;
    QElapsedTimer takeClock;
    bool active = false;
    bool takePending = false;
    bool transitionSavePending = false;
    // Catalog owns one OBS reference per native scene, including unassigned
    // scenes. Tiles are independent UI instances, keyed by group and scene.
    struct SceneRecord { obs_source_t *source = nullptr; QString name; };
    QList<SceneRecord> sceneCatalog;
    QList<SceneTile *> tiles;
    QHash<QString,QHash<QString,SceneTile *>> groupTiles;
    QTimer geometryTimer;
    QTimer layoutTimer;
    bool settlingGeometry = false;
    bool scrollSyncQueued = false;
    bool selectionRefreshPending = false;
    static constexpr int gap = 6;

    struct LocalFade {
        obs_source_t *scene;
        obs_sceneitem_t *item;
        obs_source_t *previous;
        obs_source_t *fade;
        bool show;
        uint32_t previousDuration;
        uint32_t duration;
        QElapsedTimer elapsed;
    };
    QList<LocalFade> localFades;

    static bool transitionRunning(obs_source_t *tr) {
        if(!tr) return false;
        const float t=obs_transition_get_time(tr);
        return t>=0.0f && t<1.0f && obs_source_active(tr);
    }
    // Enumeration checks actual membership, not merely a retained item's
    // parent pointer. The caller retains the item and, when committing, holds
    // the graphics lock. This does not claim to serialize arbitrary third-party edits.
    static bool itemStillInScene(obs_scene_t *scene,obs_sceneitem_t *item) {
        if(!scene || !item) return false;
        struct Match {obs_sceneitem_t *item; bool found=false;} match{item};
        obs_scene_enum_items(scene,[](obs_scene_t *,obs_sceneitem_t *candidate,void *data){
            auto *m=static_cast<Match *>(data);
            if(candidate==m->item) {m->found=true;return false;}
            return true;
        },&match);
        return match.found;
    }
    void finishLocalFades(bool shutdown=false) {
        for(int i=int(localFades.size())-1;i>=0;--i) {
            auto &job=localFades[i];
            if(!shutdown && job.elapsed.elapsed()<qint64(job.duration)+250) continue;
            if(!shutdown && transitionRunning(job.fade) && job.elapsed.elapsed()<qint64(job.duration)+2000) continue;
            // The retained item might have been removed. Never restore into a detached item
            // or overwrite a transition selected by the user in the meantime.
            obs_enter_graphics();
            if(itemStillInScene(obs_scene_from_source(job.scene),job.item) &&
               obs_sceneitem_get_transition(job.item,job.show)==job.fade) {
                if(obs_source_active(job.fade)) obs_transition_force_stop(job.fade);
                obs_sceneitem_set_transition(job.item,job.show,job.previous);
                if(obs_sceneitem_get_transition_duration(job.item,job.show)==job.duration)
                    obs_sceneitem_set_transition_duration(job.item,job.show,job.previousDuration);
                if(!shutdown) transitionSavePending=true;
            }
            obs_leave_graphics();
            if(job.previous) obs_source_release(job.previous);
            obs_source_release(job.fade);
            obs_sceneitem_release(job.item);
            obs_source_release(job.scene);
            localFades.removeAt(i);
        }
    }
    void quickSource(obs_source_t *sceneSource,int64_t id,const QString &uuid,int mode) {
        if(sourceLocked(sceneSource) || mode<0 || mode>3) return;
        auto *scene=obs_scene_from_source(sceneSource);
        if(!scene) return;
        const bool exclusive=exclusiveSources->isChecked();
        const auto pins=exclusivePinsByScene.value(sceneKey(sceneSource)).toStringList();
        const bool targetPinned=pins.contains(exclusiveItemKey(id,uuid));
        const bool thumbnail=mode==3;
        if(thumbnail && (!exclusive || targetPinned)) return;
        // Retain every direct scene item under OBS's enumeration lock. Never
        // rely on a borrowed item returned by find_sceneitem_by_id.
        struct Snapshot {
            QList<obs_sceneitem_t *> items;
            ~Snapshot(){for(auto *item:items) obs_sceneitem_release(item);}
        } snapshot;
        obs_scene_enum_items(scene,[](obs_scene_t *,obs_sceneitem_t *item,void *data){
            auto *snap=static_cast<Snapshot *>(data);
            obs_sceneitem_addref(item); snap->items.append(item); return true;
        },&snapshot);
        obs_sceneitem_t *target=nullptr;
        for(auto *item:snapshot.items) {
            auto *source=obs_sceneitem_get_source(item);
            if(source && obs_sceneitem_get_id(item)==id && sceneKey(source)==uuid) {target=item;break;}
        }
        if(!target) return;
        auto *targetSource=obs_sceneitem_get_source(target);
        if((mode==1 || mode==2) && obs_sceneitem_is_group(target)) return;
        if(mode==2 && !(obs_source_get_output_flags(targetSource)&OBS_SOURCE_VIDEO)) return;
        const bool show=exclusiveDesired(obs_sceneitem_visible(target),thumbnail);
        // A hidden outgoing item may still be fading. Do not start another
        // exclusive take while an unpinned sibling is still transitioning.
        if(exclusive && !targetPinned && show) {
            for(auto *item:snapshot.items) {
                auto *source=obs_sceneitem_get_source(item);
                if(!source || pins.contains(exclusiveItemKey(obs_sceneitem_get_id(item),sceneKey(source)))) continue;
                bool settling=false;
                for(const auto &job:localFades) if(job.item==item) {settling=true;break;}
                if(settling || transitionRunning(obs_sceneitem_get_transition(item,true)) ||
                   transitionRunning(obs_sceneitem_get_transition(item,false))) {
                    reportControlMessage("Exclusive switch blocked: previous visibility transition is still settling.");return;
                }
            }
        }
        struct Change {
            obs_sceneitem_t *item;
            bool show;
            int mode;
            obs_source_t *fade=nullptr;
        };
        struct Plan {
            QList<Change> changes;
            ~Plan(){for(const auto &c:changes) if(c.fade) obs_source_release(c.fade);}
        } plan;
        const int actionMode=thumbnail?1:mode;
        // Show the incoming item first, then hide outgoing peers. Submit all
        // changes under one graphics lock so no intermediate video frame is
        // rendered by OBS. AUTO may still blend/overlap during its effects.
        if(obs_sceneitem_visible(target)!=show) plan.changes.append(Change{target,show,actionMode});
        for(auto *item:snapshot.items) {
            if(item==target) continue;
            auto *source=obs_sceneitem_get_source(item);
            if(!source) continue;
            const bool pinned=pins.contains(exclusiveItemKey(obs_sceneitem_get_id(item),sceneKey(source)));
            if(exclusiveHidePeer(exclusive,targetPinned,show,pinned,obs_sceneitem_visible(item))) {
                const bool canFade=!obs_sceneitem_is_group(item) && (obs_source_get_output_flags(source)&OBS_SOURCE_VIDEO);
                // Non-video/group peers are cut when the selected operation is AUTO.
                plan.changes.append(Change{item,false,actionMode==2&&!canFade?1:actionMode});
            }
        }
        if(plan.changes.isEmpty()) return;
        // Preflight the entire batch before changing visibility. Allocation of
        // any missing temporary fade happens outside OBS's scene mutexes.
        for(auto &c:plan.changes) {
            if(!itemStillInScene(scene,c.item)) return;
            for(const auto &job:localFades) if(job.item==c.item) {
                reportControlMessage("Source switch blocked: visibility transition still settling.");return;
            }
            if((exclusive || c.mode!=0) && (transitionRunning(obs_sceneitem_get_transition(c.item,true)) ||
               transitionRunning(obs_sceneitem_get_transition(c.item,false)))) {
                reportControlMessage("Source switch blocked: visibility transition running.");return;
            }
            if(c.mode==2) {
                auto *old=obs_sceneitem_get_transition(c.item,c.show);
                if(!old || QString::fromUtf8(obs_source_get_id(old))=="cut_transition") {
                    c.fade=obs_source_create_private("fade_transition","Director temporary source fade",nullptr);
                    if(!c.fade) {reportControlMessage("Source AUTO: Fade unavailable.");return;}
                }
            }
        }
        if(sourceLocked(sceneSource)) return;
        const uint32_t duration=uint32_t(qBound(50,obs_frontend_get_transition_duration(),20000));
        obs_enter_graphics();
        // Recheck the retained items before executing any action.
        for(const auto &c:plan.changes) if(!itemStillInScene(scene,c.item) || obs_sceneitem_visible(c.item)==c.show) {
            obs_leave_graphics(); return;
        }
        bool failed=false;
        for(auto &c:plan.changes) {
            auto *old=obs_sceneitem_get_transition(c.item,c.show);
            bool applied=false;
            if(c.mode==1) {
                auto *saved=old?obs_source_get_ref(old):nullptr;
                if(saved) obs_sceneitem_set_transition(c.item,c.show,nullptr);
                applied=obs_sceneitem_set_visible(c.item,c.show);
                if(saved) {obs_sceneitem_set_transition(c.item,c.show,saved);obs_source_release(saved);}
            } else if(c.mode==2 && c.fade) {
                LocalFade job{obs_source_get_ref(sceneSource),c.item,old?obs_source_get_ref(old):nullptr,c.fade,c.show,
                    obs_sceneitem_get_transition_duration(c.item,c.show),duration,{}};
                obs_sceneitem_addref(c.item);
                obs_sceneitem_set_transition(c.item,c.show,c.fade);
                obs_sceneitem_set_transition_duration(c.item,c.show,duration);
                job.elapsed.start();
                localFades.append(job);
                c.fade=nullptr; // ownership transferred to LocalFade
                applied=obs_sceneitem_set_visible(c.item,c.show);
            } else {
                applied=obs_sceneitem_set_visible(c.item,c.show);
            }
            if(!applied) {failed=true;break;}
        }
        obs_leave_graphics();
        if(failed) reportControlMessage("OBS rejected a source visibility change. Check the scene before continuing.");
    }
    bool sceneActionAvailable() const {
        return active && !takePending && localFades.isEmpty() && !outputBusy() &&
               currentCollectionKey()==collectionKey;
    }
    void selectSceneSafely(obs_source_t *target) {
        if(!target) return;
        if(!sceneActionAvailable()) {
            reportControlMessage("Scene selection blocked: transition still running or collection changing.");
            return;
        }
        auto *ref=obs_source_get_ref(target);
        if(!ref) return;
        if(obs_frontend_preview_program_mode_active()) {
            obs_frontend_set_current_preview_scene(ref);
        } else {
            auto *current=obs_frontend_get_current_scene();
            const bool same=current==ref;
            if(current) obs_source_release(current);
            if(!same) {
                // Same settling guard as a tile AUTO; don't change the chosen transition.
                takePending=true;
                takeClock.start();
                obs_frontend_set_current_scene(ref);
                syncTransitions();
            }
        }
        obs_source_release(ref);
        queueSelectionRefresh();
    }
    void quickScene(obs_source_t *target,bool cut) {
        if(!sceneActionAvailable() || !target) return;
        auto *ref=obs_source_get_ref(target);
        if(!ref) return;
        if(!obs_frontend_preview_program_mode_active()) {
            auto *current=obs_frontend_get_current_scene();
            const bool same=current==ref;
            if(current) obs_source_release(current);
            if(!same && (!cut || prepareCut(ref))) {
                takePending=true;
                takeClock.start();
                // Direct mode uses the native current-scene operation, not a
                // Studio Mode take. The shared cut restoration runs afterwards.
                obs_frontend_set_current_scene(ref);
                syncTransitions();
            }
            obs_source_release(ref);
            queueSelectionRefresh();
            return;
        }
        // Select, then verify the exact target before triggering an OBS take.
        obs_frontend_set_current_preview_scene(ref);
        auto *selected=obs_frontend_get_current_preview_scene();
        if(selected==ref) take(cut);
        else reportControlMessage("Quick take blocked: Preview selection did not match.");
        if(selected) obs_source_release(selected);
        obs_source_release(ref);
        queueSelectionRefresh();
    }

    bool outputBusy() const
    {
        auto *output = obs_get_output_source(0);
        float t = output && obs_source_get_type(output)==OBS_SOURCE_TYPE_TRANSITION
            ? obs_transition_get_time(output) : 1.0f;
        if (output)
            obs_source_release(output);
        return t > 0.0f && t < 1.0f;
    }

    bool releaseCut(bool restore)
    {
        // Detach our state before calling the frontend, which can emit events.
        auto *previous=std::exchange(restoreTransition,nullptr);
        auto *cut=std::exchange(temporaryCut,nullptr);
        bool restored=false;
        if(restore && previous && cut) {
            auto *current=obs_frontend_get_current_transition();
            obs_frontend_source_list list={};
            obs_frontend_get_transitions(&list);
            bool previousAvailable=false;
            for(size_t i=0;i<list.sources.num;++i)
                if(list.sources.array[i]==previous) {previousAvailable=true;break;}
            // Respect external selection/deletion, and never restore a stale
            // transition from another collection.
            if(current==cut && previousAvailable) {
                obs_frontend_set_current_transition(previous);
                restored=true;
            }
            obs_frontend_source_list_free(&list);
            if(current) obs_source_release(current);
        }
        if(previous) obs_source_release(previous);
        if(cut) obs_source_release(cut);
        return restored;
    }

    void updateTake()
    {
        // Give OBS at least one render cycle before restoring a temporary cut.
        if (takePending && takeClock.elapsed() >= 250 && !outputBusy()) {
            if(releaseCut(true)) transitionSavePending=true;
            takePending = false;
        }
    }

    void updateCentralControlsVisibility()
    {
        // Independent visibility; hiding controls must not change OBS transition settings.
        const bool show=transitionsBox->isChecked();
        if(!show) {
            if(transitionBox->hasFocus()) transitionBox->clearFocus();
            if(durationBox->hasFocus()) durationBox->clearFocus();
        }
        centralControls->setVisible(show);
    }

    void syncTransitions()
    {
        obs_frontend_source_list list = {};
        obs_frontend_get_transitions(&list);
        QStringList names;
        auto *current = obs_frontend_get_current_transition();
        int currentIndex = -1;
        bool hasCut = false;
        for (size_t i = 0; i < list.sources.num; ++i) {
            auto *tr = list.sources.array[i];
            if (!tr)
                continue;
            if (tr == current)
                currentIndex = int(names.size());
            names.append(QString::fromUtf8(obs_source_get_name(tr)));
            if (QString::fromUtf8(obs_source_get_id(tr)) == "cut_transition")
                hasCut = true;
        }
        const QSignalBlocker comboBlock(transitionBox);
        const QSignalBlocker durationBlock(durationBox);
        if (names != transitionNames) {
            transitionNames = names;
            transitionBox->clear();
            transitionBox->addItems(names);
        }
        transitionBox->setCurrentIndex(currentIndex);
        if (!durationBox->hasFocus())
            durationBox->setValue(obs_frontend_get_transition_duration());
        bool busy = takePending || !localFades.isEmpty() || outputBusy();
        bool studio = obs_frontend_preview_program_mode_active();
        studioBox->setEnabled(!busy);
        takePanel->setVisible(studio);
        transitionBox->setEnabled(!busy && !names.isEmpty());
        durationBox->setEnabled(!busy && current && !obs_transition_fixed(current));
        // The global buttons remain hidden in Direct mode; their availability
        // is also used by quick scene tiles in both modes.
        cutButton->setEnabled(!busy && hasCut);
        autoButton->setEnabled(!busy && current);
        if (current)
            obs_source_release(current);
        obs_frontend_source_list_free(&list);
    }

    bool transitionSettingsAvailable() const
    {
        return sceneActionAvailable();
    }

    void reportControlMessage(const QString &message)
    {
        controlMessage->setText(message);
        controlMessage->show();
        QTimer::singleShot(4000,this,[this,message](){
            if(controlMessage->text()==message) {controlMessage->clear();controlMessage->hide();}
        });
    }

    void selectTransition(const QString &name)
    {
        if (!transitionSettingsAvailable())
            return;
        obs_frontend_source_list list = {};
        obs_frontend_get_transitions(&list);
        for (size_t i = 0; i < list.sources.num; ++i) {
            auto *tr = list.sources.array[i];
            if (tr && QString::fromUtf8(obs_source_get_name(tr)) == name) {
                obs_frontend_set_current_transition(tr);
                break;
            }
        }
        obs_frontend_source_list_free(&list);
        syncTransitions();
    }

    bool prepareCut(obs_source_t *target)
    {
        // Respect per-scene overrides instead of editing private OBS settings.
        auto *settings = obs_source_get_private_settings(target);
        QString overrideName;
        if (settings) {
            overrideName = QString::fromUtf8(obs_data_get_string(settings, "transition"));
            obs_data_release(settings);
        }
        obs_frontend_source_list list = {};
        obs_frontend_get_transitions(&list);
        obs_source_t *cutSource = nullptr;
        bool conflictingOverride = false;
        for (size_t i = 0; i < list.sources.num; ++i) {
            auto *tr = list.sources.array[i];
            if (!tr)
                continue;
            bool isCut = QString::fromUtf8(obs_source_get_id(tr)) == "cut_transition";
            if (isCut)
                cutSource = tr;
            if (!isCut && !overrideName.isEmpty() && overrideName == QString::fromUtf8(obs_source_get_name(tr)))
                conflictingOverride = true;
        }
        if (!cutSource || conflictingOverride) {
            reportControlMessage(conflictingOverride ? "CUT blocked: scene has a transition override." : "CUT transition unavailable.");
            obs_frontend_source_list_free(&list);
            obs_log(LOG_WARNING, "Multiview Director: direct or studio CUT blocked by transition availability/override");
            return false;
        }
        auto *previous = obs_frontend_get_current_transition();
        if (previous != cutSource) {
            restoreTransition = previous;
            temporaryCut = obs_source_get_ref(cutSource);
            obs_frontend_set_current_transition(cutSource);
        } else if (previous) {
            obs_source_release(previous);
        }
        obs_frontend_source_list_free(&list);
        return true;
    }

    void take(bool cut)
    {
        if (!sceneActionAvailable() || !obs_frontend_preview_program_mode_active())
            return;
        auto *pvw = obs_frontend_get_current_preview_scene();
        // The native OBS transition also supports a new state of the SAME
        // scene in Studio Mode (with native scene duplication enabled).
        if (!pvw) {
            reportControlMessage("No Preview scene available.");
            return;
        }
        if (cut && !prepareCut(pvw)) {
            obs_source_release(pvw);
            return;
        }
        obs_source_release(pvw);
        takePending = true;
        takeClock.start();
        cutButton->setEnabled(false);
        autoButton->setEnabled(false);
        obs_frontend_preview_program_trigger_transition();
        syncTransitions();
    }

    void resizeMonitors()
    {
        if (!monitorsBox->isChecked())
            return;
        obs_video_info vi = {};
        double ratio = 9.0 / 16.0;
        if (obs_get_video_info(&vi) && vi.base_width && vi.base_height)
            ratio = double(vi.base_height) / double(vi.base_width);
        const bool studio=obs_frontend_preview_program_mode_active();
        int w = qMax(7, studio ? (monitorPanel->width() - 6) / 2 : monitorPanel->width());
        // Keep space for the scene grid in typical docks.
        int automaticHeight = qBound(MonitorPreviewMin, height() / 2 - 50, MonitorPreviewMax);
        // Keep controls and a usable workspace accessible in a small dock.
        int heightBudget = qMin(monitorHeight > 0 ? monitorHeight : automaticHeight,
                                qMax(36,height()-300));
        w = qMin(w, qMax(7, qRound(heightBudget / ratio) + 6));
        actualMonitorHeight=qMax(1,qRound((w-6)*ratio));
        if(studio) previewMonitor->sizeForWidth(w, ratio);
        programMonitor->sizeForWidth(w, ratio);
        if(monitorPanel->minimumHeight()!=programMonitor->height())
            monitorPanel->setFixedHeight(programMonitor->height());
        monitorPanel->layout()->activate();
    }

    QString currentCollectionKey() const
    {
        char *name = obs_frontend_get_current_scene_collection();
        QByteArray bytes = name ? QByteArray(name) : QByteArray("default");
        if (name)
            bfree(name);
        return QString("groups/%1").arg(QString::fromLatin1(
            QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()));
    }

    void saveGroups()
    {
        if (collectionKey.isEmpty())
            return;
        QVariantList list;
        for (const auto &group : groups) {
            QVariantMap map;
            map.insert("id", group.id);
            map.insert("name", group.name);
            map.insert("columns", group.legacyColumns);
            map.insert("collapsed", group.collapsed);
            map.insert("scenes", group.scenes);
            list.append(map);
        }
        DirectorSettings settings;
        // Keep the V013.4 layout untouched for rollback. V2 stores independent
        // ordered memberships; unassigned scenes need no separate list.
        settings.setValue(collectionKey + "/layoutV2", list);
        settings.sync();
    }

    void loadGroups()
    {
        collectionKey = currentCollectionKey();
        missingMembershipReported=false;
        DirectorSettings settings;
        pinnedScenes=settings.value(collectionKey+"/pinnedSources").toStringList();
        exclusivePinsByScene=settings.value(collectionKey+"/exclusivePinsV1").toMap();
        { const QSignalBlocker b(exclusiveSources); exclusiveSources->setChecked(settings.value(collectionKey+"/exclusiveSources",false).toBool()); }
        { const QSignalBlocker b(autoFollow); autoFollow->setChecked(settings.value(collectionKey+"/autoFollowSources",true).toBool()); }
        { const QSignalBlocker b(sceneTileBox); sceneTileBox->setChecked(settings.value(collectionKey+"/integratedSceneTile",false).toBool()); }
        sourceSize->setValue(nearestPreset(settings.value(collectionKey+"/sourceScale",
            nearestPreset(settings.value(collectionKey+"/sourcePreviewSize",SourceBaseHeight).toInt(),SourceBaseHeight)).toInt(),100));
        groups.clear();
        groupScales.clear();
        migrateGroupLayout = !settings.contains(collectionKey + "/layoutV2");
        initialGroupPopulation = migrateGroupLayout && !settings.contains(collectionKey + "/layout");
        const auto list = settings.value(collectionKey + (migrateGroupLayout ? "/layout" : "/layoutV2")).toList();
        QSet<QString> groupIds;
        for (const auto &value : list) {
            const auto map = value.toMap();
            DirectorGroup group;
            group.id = map.value("id").toString();
            group.name = map.value("name").toString();
            group.legacyColumns = qBound(0,map.value("columns").toInt(),8);
            group.collapsed = map.value("collapsed").toBool();
            group.scenes = map.value("scenes").toStringList();
            if (!group.id.isEmpty() && !groupIds.contains(group.id)) {
                groupIds.insert(group.id);
                groups.append(group);
            }
        }
        if (groups.isEmpty())
            groups.append(DirectorGroup{QStringLiteral("default"), QStringLiteral("Scenes"), false, {}});
        for (const auto &group:groups)
            groupScales.insert(group.id,nearestPreset(settings.value(collectionKey+"/groupScale/"+group.id,
                nearestPreset(settings.value(collectionKey+"/groupHeight/"+group.id,0).toInt(),SceneBaseHeight)).toInt(),100));
        groupingDirty = true;
    }

    void reconcileGroups()
    {
        // Avoid erasing a saved layout while OBS has no collection loaded.
        if(sceneCatalog.isEmpty()) return;
        QStringList live;
        for(const auto &entry:sceneCatalog) live.append(sceneKey(entry.source));
        bool changed = migrateGroupLayout;
        int missing=0, matched=0;
        for(auto &group:groups) {
            QStringList keep;
            QSet<QString> seen;
            for(const auto &id:group.scenes) {
                if(id.isEmpty() || seen.contains(id)) continue;
                keep.append(id);
                seen.insert(id);
                if(live.contains(id)) ++matched; else ++missing;
            }
            if(keep!=group.scenes) { group.scenes=keep; changed=true; }
        }
        // Do not infer identity by name or remove unavailable memberships.
        // This also makes imports from a different legacy installation safe:
        // unmatched UUIDs remain recoverable and never produce native tiles.
        if(missing && !missingMembershipReported) {
            missingMembershipReported=true;
            obs_log(LOG_WARNING,"Multiview Director: %d unavailable scene memberships retained (%d matched). Review Organize; no memberships deleted.",missing,matched);
        }
        // Only a genuinely new installation starts with all existing scenes.
        // Later additions stay unassigned until the user checks them.
        if(initialGroupPopulation && !groups.isEmpty()) {
            groups.first().scenes=live;
            initialGroupPopulation=false;
            changed=true;
        }
        migrateGroupLayout=false;
        if(changed) { groupingDirty=true; saveGroups(); }
    }

    // Called after old layout items have been removed. Reuse tiles by their
    // group/scene identity; never share a QWidget between two layouts.
    void reconcileGroupTiles()
    {
        QHash<QString,SceneRecord> catalog;
        for(const auto &entry:sceneCatalog) catalog.insert(sceneKey(entry.source),entry);
        QHash<QString,QSet<QString>> wanted;
        for(const auto &group:groups) {
            QSet<QString> ids;
            for(const auto &id:group.scenes) if(catalog.contains(id)) ids.insert(id);
            wanted.insert(group.id,ids);
        }
        for(const auto &groupId:groupTiles.keys()) {
            auto &existing=groupTiles[groupId];
            for(const auto &id:existing.keys()) {
                if(!wanted.value(groupId).contains(id)) {
                    auto *tile=existing.take(id);
                    tiles.removeAll(tile);
                    delete tile;
                }
            }
            if(existing.isEmpty()) groupTiles.remove(groupId);
        }
        for(const auto &group:groups) {
            for(const auto &id:group.scenes) {
                if(!catalog.contains(id) || groupTiles.value(group.id).contains(id)) continue;
                const auto entry=catalog.value(id);
                auto *tile=new SceneTile(entry.source,entry.name,sceneGrid->parentWidget());
                tile->hide();
                tiles.append(tile);
                groupTiles[group.id].insert(id,tile);
                tile->installSelection([this](obs_source_t *scene){selectSceneSafely(scene);});
                tile->installQuick([this,tile](bool cut){quickScene(tile->getSource(),cut);});
                tile->setSourceOpen(pinnedScenes.contains(id));
                connect(tile->sourceToggle(),&QToolButton::toggled,this,[this,tile](bool open){toggleSourcePanel(tile->getSource(),open);});
            }
        }
    }

    // Layout items are disposable, but the live GPU widgets are not.
    static void removeLayoutItems(QLayout *layout)
    {
        while (auto *item = layout->takeAt(0)) {
            if (auto *child = item->layout()) {
                removeLayoutItems(child);
                // The child layout is also the QLayoutItem; delete once.
            }
            delete item;
        }
    }

    void clearLayout()
    {
        removeLayoutItems(sceneGrid);
        for (auto *header : groupHeaders) delete header;
        for (auto *buttons : groupSizeButtons) delete buttons;
        groupHeaders.clear();
        groupSizeButtons.clear();
    }

    void organizeGroups()
    {
        if (!active || organizerOpen)
            return;
        organizerOpen = true;
        const QString originalCollection = collectionKey;
        QDialog dialog(this);
        dialog.setWindowTitle("Multiview Director - Organize scenes");
        dialog.resize(700, 600);
        auto *layout = new QVBoxLayout(&dialog);
        auto *help = new QLabel("Select a group on the right, then check its scenes on the left. Scenes can belong to multiple groups. Select a row to reorder it, or drag scenes within their group. Group changes apply with OK.", &dialog);
        help->setWordWrap(true);
        layout->addWidget(help);
        const TileAppearance originalAppearance=tileAppearance;
        layout->addWidget(new QLabel("Tile appearance - live preview (Cancel restores original)",&dialog));
        auto *appearanceRow=new QHBoxLayout();
        auto *appearanceGroup=new QButtonGroup(&dialog);
        appearanceGroup->setExclusive(true);
        const char *appearanceNames[]={"Classic","Minimal","Strip"};
        const char *appearanceTips[]={"Colored frame and footer","Thin status outline","Bottom status accent"};
        for(int i=0;i<3;++i) {
            const auto appearance=static_cast<TileAppearance>(i);
            auto *choice=new QToolButton(&dialog);
            choice->setText(appearanceNames[i]);
            choice->setAccessibleName(appearanceNames[i]);
            choice->setToolTip(appearanceTips[i]);
            choice->setIcon(appearancePreviewIcon(appearance));
            choice->setIconSize(QSize(162,54));
            choice->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            choice->setCheckable(true);
            choice->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            choice->setStyleSheet("QToolButton{border:2px solid palette(mid);border-radius:5px;padding:5px;}"
                                  "QToolButton:hover{border-color:palette(highlight);}"
                                  "QToolButton:checked{background-color:#365579;border-color:#79baff;color:white;}");
            appearanceGroup->addButton(choice,i);
            choice->setChecked(tileAppearance==appearance);
            appearanceRow->addWidget(choice,1);
            connect(choice,&QToolButton::clicked,&dialog,[this,appearance,originalCollection](){
                if(!active || collectionKey!=originalCollection || tileAppearance==appearance) return;
                tileAppearance=appearance;
                refreshScenes(); // Existing scene and source tiles restyle in place.
            });
        }
        layout->addLayout(appearanceRow);
        auto *tree = new OrganizerTree(&dialog);
        tree->setColumnCount(1);
        tree->setHeaderLabels({"Groups / scenes"});
        tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        auto *membership = new QTreeWidget(&dialog);
        membership->setColumnCount(1);
        membership->setHeaderLabels({"Available OBS scenes"});
        membership->header()->setSectionResizeMode(0,QHeaderView::Stretch);
        membership->setRootIsDecorated(false);
        membership->setSelectionMode(QAbstractItemView::SingleSelection);
        // A selected row must remain recognizable while the user checks scenes
        // in the other list or uses the group controls.
        QPalette selectionPalette=tree->palette();
        selectionPalette.setColor(QPalette::Inactive,QPalette::Highlight,
                                  selectionPalette.color(QPalette::Active,QPalette::Highlight));
        selectionPalette.setColor(QPalette::Inactive,QPalette::HighlightedText,
                                  selectionPalette.color(QPalette::Active,QPalette::HighlightedText));
        tree->setPalette(selectionPalette);
        tree->setStyleSheet("QTreeView::item:selected { background-color:#365579; color:#ffffff; }");
        tree->setAllColumnsShowFocus(true);
        auto *membershipColumn=new QVBoxLayout();
        auto *targetLabel=new QLabel("Select a group on the right",&dialog);
        targetLabel->setTextFormat(Qt::PlainText);
        targetLabel->setWordWrap(true);
        membershipColumn->addWidget(targetLabel);
        membershipColumn->addWidget(membership,1);
        auto *groupsColumn=new QVBoxLayout();
        auto *groupHint=new QLabel("Select a group or a scene to reorder it",&dialog);
        groupHint->setWordWrap(true);
        groupsColumn->addWidget(groupHint);
        auto *groupListRow=new QHBoxLayout();
        groupListRow->addWidget(tree,1);
        auto *arrowColumn=new QVBoxLayout();
        groupListRow->addLayout(arrowColumn);
        groupsColumn->addLayout(groupListRow,1);
        auto *groupActions=new QHBoxLayout();
        groupsColumn->addLayout(groupActions);
        auto *lists=new QHBoxLayout();
        lists->addLayout(membershipColumn,1);
        lists->addLayout(groupsColumn,1);
        layout->addLayout(lists,1);
        QHash<QString, QString> names;
        for(const auto &entry:sceneCatalog) {
            const QString id=sceneKey(entry.source);
            names.insert(id,entry.name);
            auto *item=new QTreeWidgetItem(membership,QStringList{entry.name});
            item->setData(0,IdRole,id);
            item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsUserCheckable);
            item->setCheckState(0,Qt::Unchecked);
        }
        // Missing memberships remain visible in Organize only. They can be
        // explicitly unchecked, but cannot be added to another group.
        QSet<QString> unavailable;
        for(const auto &group:groups) for(const auto &id:group.scenes) {
            if(names.contains(id) || unavailable.contains(id)) continue;
            unavailable.insert(id);
            auto *item=new QTreeWidgetItem(membership,QStringList{QString("Unavailable scene (%1)").arg(id.left(8))});
            item->setData(0,IdRole,id);
            item->setToolTip(0,QString("Saved scene is not currently available. Uncheck to remove from this group. UUID: %1").arg(id));
            item->setFlags(Qt::ItemIsSelectable|Qt::ItemIsUserCheckable);
            item->setCheckState(0,Qt::Unchecked);
        }
        auto addSceneRow = [&](QTreeWidgetItem *parent, const QString &id) {
            auto *item = new QTreeWidgetItem(parent, QStringList{names.value(id,QString("Unavailable scene (%1)").arg(id.left(8)))});
            if(unavailable.contains(id)) item->setToolTip(0,QString("Saved UUID: %1").arg(id));
            item->setData(0, IdRole, id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        };
        auto addGroupRow = [&](const DirectorGroup &group) {
            auto *item = new QTreeWidgetItem(QStringList{group.name});
            item->setData(0, IdRole, group.id);
            item->setData(0, LegacyColumnsRole, group.legacyColumns);
            item->setData(0, CollapsedRole, group.collapsed);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
            QFont groupFont=tree->font();
            groupFont.setBold(true);
            item->setFont(0,groupFont);
            tree->insertTopLevelItem(tree->topLevelItemCount(), item);
            for (const auto &id : group.scenes)
                addSceneRow(item, id);
            item->setExpanded(true);
            return item;
        };
        for (const auto &group : groups)
            addGroupRow(group);
        auto *add = new QPushButton("+ Group", &dialog);
        add->setToolTip("Create a new group");
        auto makeAction = [&](OrganizerAction action,const QString &label) {
            auto *button=new QToolButton(&dialog);
            button->setIcon(organizerActionIcon(action,button->palette()));
            button->setIconSize(QSize(18,18));
            button->setFixedSize(30,30);
            button->setToolTip(label);
            button->setAccessibleName(label);
            button->setEnabled(false);
            return button;
        };
        auto *rename=makeAction(OrganizerAction::Rename,"Rename selected group");
        auto *remove=makeAction(OrganizerAction::Remove,"Remove selected group (keeps OBS scenes)");
        auto *up=makeAction(OrganizerAction::Up,"Move selected row up");
        auto *down=makeAction(OrganizerAction::Down,"Move selected row down");
        arrowColumn->addWidget(up);
        arrowColumn->addWidget(down);
        arrowColumn->addStretch(1);
        groupActions->addWidget(add);
        groupActions->addStretch(1);
        groupActions->addWidget(rename);
        groupActions->addWidget(remove);
        // currentItem() can remain set even after selection has been cleared.
        // Only a genuinely selected row is a valid target for an action.
        auto selectedRow = [&]() -> QTreeWidgetItem * {
            const auto items=tree->selectedItems();
            return items.size()==1?items.first():nullptr;
        };
        auto selectedGroup = [&]() -> QTreeWidgetItem * {
            auto *item=selectedRow();
            return item && item->parent()?item->parent():item;
        };
        auto selectRow = [&](QTreeWidgetItem *item) {
            tree->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
        };
        auto syncMembership = [&]() {
            const QSignalBlocker block(membership);
            auto *row=selectedRow();
            auto *group=selectedGroup();
            membership->setEnabled(group!=nullptr);
            const bool groupSelected=row && !row->parent();
            rename->setEnabled(groupSelected);
            remove->setEnabled(groupSelected && tree->topLevelItemCount()>1);
            remove->setToolTip(tree->topLevelItemCount()<=1?
                "At least one group must remain":"Remove selected group (keeps OBS scenes)");
            int index=-1, count=0;
            if(row) {
                auto *parent=row->parent();
                index=parent?parent->indexOfChild(row):tree->indexOfTopLevelItem(row);
                count=parent?parent->childCount():tree->topLevelItemCount();
            }
            up->setEnabled(index>0);
            down->setEnabled(index>=0 && index+1<count);
            up->setToolTip(row && row->parent()?"Move selected scene up":"Move selected group up");
            down->setToolTip(row && row->parent()?"Move selected scene down":"Move selected group down");
            QSet<QString> ids;
            if(group) for(int i=0;i<group->childCount();++i)
                ids.insert(group->child(i)->data(0,IdRole).toString());
            targetLabel->setText(group?QString("Editing group: %1 (%2 scenes)").arg(group->text(0)).arg(ids.size()):
                                       QString("Select a group on the right"));
            for(int i=0;i<membership->topLevelItemCount();++i) {
                auto *item=membership->topLevelItem(i);
                const QString id=item->data(0,IdRole).toString();
                const bool member=ids.contains(id);
                item->setFlags(Qt::ItemIsSelectable|Qt::ItemIsUserCheckable|
                    ((!unavailable.contains(id)||member)?Qt::ItemIsEnabled:Qt::NoItemFlags));
                item->setCheckState(0,member?Qt::Checked:Qt::Unchecked);
            }
        };
        connect(tree,&QTreeWidget::itemSelectionChanged,&dialog,[&](){syncMembership();});
        connect(tree,&QTreeWidget::itemCollapsed,&dialog,[&](QTreeWidgetItem *item){
            auto *row=selectedRow();
            if(row && row->parent()==item) selectRow(item);
        });
        connect(membership,&QTreeWidget::itemChanged,&dialog,[&](QTreeWidgetItem *item,int column){
            auto *group=selectedGroup();
            if(!group || column!=0 || !item) return;
            const QString id=item->data(0,IdRole).toString();
            QTreeWidgetItem *existing=nullptr;
            for(int i=0;i<group->childCount();++i)
                if(group->child(i)->data(0,IdRole).toString()==id) {existing=group->child(i);break;}
            if(item->checkState(0)==Qt::Checked) {
                if(!existing && !unavailable.contains(id)) addSceneRow(group,id);
                group->setExpanded(true);
            } else if(existing) {
                if(selectedRow()==existing) selectRow(group);
                delete group->takeChild(group->indexOfChild(existing));
            }
            syncMembership();
        });
        // No implicit target on entry: choose a group before editing memberships.
        tree->setCurrentItem(nullptr);
        tree->clearSelection();
        if(auto *choice=appearanceGroup->checkedButton()) choice->setFocus(Qt::OtherFocusReason);
        syncMembership();
        connect(add, &QPushButton::clicked, &dialog, [&]() {
            bool ok = false;
            QString name = QInputDialog::getText(&dialog, "New group", "Group name:", QLineEdit::Normal, "", &ok).trimmed();
            if (!ok || name.isEmpty()) return;
            DirectorGroup group{QUuid::createUuid().toString(QUuid::WithoutBraces), name, false, {}};
            auto *item = addGroupRow(group);
            item->setExpanded(true);
            selectRow(item);
            syncMembership();
        });
        connect(rename, &QToolButton::clicked, &dialog, [&]() {
            auto *item = selectedRow();
            if (!item || item->parent()) return;
            bool ok = false;
            QString name = QInputDialog::getText(&dialog, "Rename group", "Group name:", QLineEdit::Normal, item->text(0), &ok).trimmed();
            if (ok && !name.isEmpty()) { item->setText(0, name); syncMembership(); }
        });
        connect(remove, &QToolButton::clicked, &dialog, [&]() {
            auto *item = selectedRow();
            if (!item || item->parent() || tree->topLevelItemCount() <= 1) return;
            // Remove only this group's references, never the OBS scenes.
            const int index=tree->indexOfTopLevelItem(item);
            auto *destination=tree->topLevelItem(index+1<tree->topLevelItemCount()?index+1:index-1);
            selectRow(destination);
            delete tree->takeTopLevelItem(index);
            syncMembership();
        });
        auto moveRowBy = [&](int delta) {
            auto *item = selectedRow();
            if (!item) return;
            if (auto *parent = item->parent()) {
                int from = parent->indexOfChild(item), to = from + delta;
                if (to < 0 || to >= parent->childCount()) return;
                parent->takeChild(from);
                parent->insertChild(to, item);
            } else {
                int from = tree->indexOfTopLevelItem(item), to = from + delta;
                if (to < 0 || to >= tree->topLevelItemCount()) return;
                tree->takeTopLevelItem(from);
                tree->insertTopLevelItem(to, item);
                item->setExpanded(true);
            }
            selectRow(item);
            syncMembership();
        };
        connect(up, &QToolButton::clicked, &dialog, [&]() { moveRowBy(-1); });
        connect(down, &QToolButton::clicked, &dialog, [&]() { moveRowBy(1); });
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        auto *credits=new QLabel("Multiview Director 0.15.0-beta.1\nCreated by SirikStudios",&dialog);
        credits->setWordWrap(true);
        credits->setStyleSheet("color:#a0a4ad;font-size:11px;");
        layout->addWidget(credits);
        layout->addWidget(buttons);
        bool accepted = dialog.exec() == QDialog::Accepted;
        organizerOpen = false;
        if (!accepted || !active || originalCollection != collectionKey) {
            if(tileAppearance!=originalAppearance) {
                tileAppearance=originalAppearance;
                if(active) refreshScenes();
            }
            return;
        }
        DirectorSettings saved;
        saved.setValue("director/tileAppearance",int(tileAppearance));
        groups.clear();
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto *item = tree->topLevelItem(i);
            QStringList ids;
            for (int j = 0; j < item->childCount(); ++j)
                ids.append(item->child(j)->data(0, IdRole).toString());
            groups.append(DirectorGroup{item->data(0, IdRole).toString(), item->text(0),
                                        item->data(0, CollapsedRole).toBool(), ids, item->data(0, LegacyColumnsRole).toInt()});
        }
        reconcileGroups();
        saveGroups();
        groupingDirty = true;
        refreshScenes();
    }

    void relayoutTiles()
    {
        auto margins = sceneGrid->contentsMargins();
        int available = qMax(1, scrollArea->viewport()->width() - 6 - margins.left() - margins.right());
        double ratio = 9.0 / 16.0;
        obs_video_info vi = {};
        if (obs_get_video_info(&vi) && vi.base_width && vi.base_height)
            ratio = double(vi.base_height) / double(vi.base_width);
        auto groupWidth=[&](const DirectorGroup &group) {
            const int h=presetHeight(groupScales.value(group.id,100),SceneBaseHeight);
            return qMax(1,qRound(h/ratio))+2*TileInset;
        };
        auto groupColumns=[&](const DirectorGroup &group) {
            return qMax(1,(available+gap)/(groupWidth(group)+gap));
        };
        QString signature;
        for (const auto &group : groups)
            signature += group.id+":"+QString::number(groupColumns(group))+":"+QString::number(groupWidth(group))+"/";
        signature += QString::number(ratio,'g',12);
        bool rebuild = groupingDirty || signature != layoutSignature;
        if(!rebuild) return;
        if (rebuild) {
            // Preserve preset controls and native tiles on row wrapping.
            // Only structural changes replace the controls.
            if (groupingDirty) {
                clearLayout();
                // Structural changes can actually hide scenes. A pure column
                // wrap does not: retain their visible HWNDs and swap chains.
                for (auto *tile : tiles) tile->hide();
                reconcileGroupTiles();
            } else removeLayoutItems(sceneGrid);
        }
        visibleCount = 0;
        bool firstGroupHeader=true;
        for (const auto &group : groups) {
            const int liveCount=int(groupTiles.value(group.id).size());
            if (liveCount==0) continue; // unavailable memberships remain editable in Organize
            int columns = groupColumns(group);
            int tileWidth = groupWidth(group);
            QHBoxLayout *row = nullptr;
            if (rebuild) {
                if(!firstGroupHeader) sceneGrid->addSpacing(6);
                firstGroupHeader=false;
                auto *header=groupHeaders.value(group.id,nullptr);
                if (!header) {
                    header = new QToolButton(sceneGrid->parentWidget());
                    header->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
                    header->setMinimumWidth(0);
                    header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                    header->setToolTip("Click to collapse or expand this group");
                    header->setFixedHeight(24);
                    header->setStyleSheet("QToolButton {background:#353841;color:white;font-weight:normal;padding:3px;text-align:left;border:0px;border-radius:3px;}");
                    const QString id=group.id;
                    connect(header,&QToolButton::clicked,this,[this,id]() {
                        for(auto &g:groups) if(g.id==id) {g.collapsed=!g.collapsed;break;}
                        saveGroups(); groupingDirty=true; queueRelayout();
                    });
                    groupHeaders.insert(id,header);
                }
                header->setArrowType(group.collapsed ? Qt::RightArrow : Qt::DownArrow);
                header->setText(QString("%1 (%2)").arg(group.name).arg(liveCount));
                auto *sizes=groupSizeButtons.value(group.id,nullptr);
                if(!sizes) {
                    const QString id=group.id;
                    sizes=new DirectorSizeButtons(sceneGrid->parentWidget(),groupScales.value(id,100),[this,id](int percent){
                        if(!active || groupScales.value(id,100)==percent) return;
                        groupScales.insert(id,percent);
                        DirectorSettings saved;
                        saved.setValue(collectionKey+"/groupScale/"+id,percent);
                        queueRelayout();
                    });
                    groupSizeButtons.insert(id,sizes);
                }
                auto *headerRow=new QHBoxLayout();
                headerRow->setContentsMargins(0,0,0,0);
                headerRow->setSpacing(3);
                headerRow->addWidget(header,1);
                headerRow->addWidget(sizes);
                sceneGrid->addLayout(headerRow);
                header->show(); sizes->show();
            }
            if (group.collapsed) continue;
            int index=0;
            for(const auto &id:group.scenes) {
                auto *tile=groupTiles.value(group.id).value(id,nullptr);
                if(!tile) continue;
                tile->setTileGeometry(tileWidth,ratio);
                if(rebuild) {
                    if(index%columns==0) {
                        row=new QHBoxLayout();
                        row->setContentsMargins(0,0,0,0);
                        row->setSpacing(gap);
                        row->setAlignment(Qt::AlignLeft|Qt::AlignTop);
                        sceneGrid->addLayout(row);
                    }
                    row->addWidget(tile,0,Qt::AlignTop);
                    tile->show();
                }
                ++index; ++visibleCount;
            }

        }
        groupingDirty=false;
        layoutSignature=signature;
        sceneGrid->activate();
        scrollArea->widget()->updateGeometry();
    }

    void updateStatus(bool studioMode)
    {
        const int integratedCount=sceneTileBox->isChecked()?int(sourcePanels.size()):0;
        statusLabel->setText(QString("%1 tiles | %2 OBS scenes | %3 groups | %4 | GPU Live")
                                 .arg(visibleCount+integratedCount).arg(sceneCatalog.size()).arg(groups.size())
                                 .arg(studioMode ? "Studio" : "Direct"));
    }

    void syncAllPreviews(bool pause)
    {
        // LivePreview has no Q_OBJECT of its own; find QWidget children then
        // use C++ RTTI rather than an invalid qobject_cast to the subclass.
        for(auto *widget:findChildren<QWidget *>()) {
            if(auto *preview=dynamic_cast<LivePreview *>(widget)) {
                if(pause) preview->pauseDisplayForGeometry();
                else preview->syncDisplay();
            }
        }
    }

    void queuePreviewSync()
    {
        if(!active || scrollSyncQueued || LivePreview::isGeometryPaused()) return;
        scrollSyncQueued=true;
        QTimer::singleShot(0,this,[this](){
            scrollSyncQueued=false;
            if(active && !LivePreview::isGeometryPaused()) syncAllPreviews(false);
        });
    }

    void performRelayout()
    {
        if(!active) return;
        resizeMonitors();
        layoutSourceHeader();
        relayoutTiles();
        for(auto *panel:sourcePanels) panel->resizeTiles(true);
        for(auto *tile:tiles) tile->syncDisplay();
        if(!LivePreview::isGeometryPaused() && monitorsBox->isChecked()) {
            if(obs_frontend_preview_program_mode_active() && !previewMonitor->isHidden())
                previewMonitor->syncDisplay();
            programMonitor->syncDisplay();
        }
        updateStatus(obs_frontend_preview_program_mode_active());
        queuePreviewSync();
    }

    void beginGeometryChange()
    {
        if(!active || !isVisible() || settlingGeometry) return;
        if(!LivePreview::isGeometryPaused()) {
            LivePreview::setGeometryPaused(true);
            syncAllPreviews(true);
            // Cancel an already queued zero-delay layout; use the throttled
            // pass instead while the mouse is moving.
            layoutTimer.stop();
        }
        geometryTimer.start(GeometryQuietMs);
    }

    void endGeometryChange()
    {
        if(!active || !LivePreview::isGeometryPaused()) return;
        settlingGeometry=true;
        layoutTimer.stop();
        // Commit final positions while GPU rendering is still disabled.
        performRelayout();
        // Finish the outer layout as well before releasing the display pause.
        if(layout()) layout()->activate();
        if(scrollArea->widget() && scrollArea->widget()->layout())
            scrollArea->widget()->layout()->activate();
        LivePreview::setGeometryPaused(false);
        syncAllPreviews(false);
        settlingGeometry=false;
    }

    void queueRelayout()
    {
        if (!active || settlingGeometry || layoutTimer.isActive()) return;
        // Throttle layout while dragging; a trailing pass always commits the
        // final geometry, even if the last resize arrived during a pending pass.
        layoutTimer.start(LivePreview::isGeometryPaused()?GeometryLayoutMs:0);
    }

public:
    DirectorDock()
    {
        DirectorSettings settings;
        tileAppearance=static_cast<TileAppearance>(qBound(0,settings.value("director/tileAppearance",int(TileAppearance::Minimal)).toInt(),2));
        auto *mainLayout = new QVBoxLayout(this);
        mainLayout->setContentsMargins(4, 4, 4, 4);
        mainLayout->setSpacing(4);

        monitorHeight=qBound(0,settings.value("director/monitorHeight",0).toInt(),MonitorPreviewMax);
        organizeButton = new QPushButton("Organize", this);
        organizeButton->setToolTip("Create groups, select shared scenes, reorder tiles and choose appearance");
        organizeButton->setEnabled(false);
        auto *modeRow = new QHBoxLayout();
        studioBox = new QCheckBox("Studio Mode", this);
        monitorsBox = new QCheckBox("Monitors", this);
        monitorsBox->setChecked(settings.value("director/monitors", true).toBool());
        transitionsBox = new QCheckBox("Transitions", this);
        // Migrate old visibility once. Keep the two switches independent after that,
        // and leave the old setting intact for downgrade to V013.6.
        const bool previousVisibility=monitorsBox->isChecked() ||
            settings.value("director/centralTransitionControls",false).toBool();
        transitionsBox->setChecked(settings.value("director/transitionsVisible",previousVisibility).toBool());
        if(!settings.contains("director/transitionsVisible"))
            settings.setValue("director/transitionsVisible",transitionsBox->isChecked());
        modeRow->addWidget(studioBox);
        modeRow->addWidget(organizeButton);
        modeRow->addStretch(1);
        modeRow->addWidget(monitorsBox);
        modeRow->addWidget(transitionsBox);
        mainLayout->addLayout(modeRow);

        monitorPanel = new QWidget(this);
        monitorPanel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto *monitorRow = new QHBoxLayout(monitorPanel);
        monitorRow->setContentsMargins(0, 0, 0, 0);
        monitorRow->setSpacing(6);
        monitorRow->setAlignment(Qt::AlignHCenter);
        previewMonitor = new DirectorMonitor(false, monitorPanel);
        programMonitor = new DirectorMonitor(true, monitorPanel);
        monitorRow->addWidget(previewMonitor);
        monitorRow->addWidget(programMonitor);
        previewMonitor->setVisible(obs_frontend_preview_program_mode_active());
        mainLayout->addWidget(monitorPanel);
        monitorGrip=new DirectorResizeGrip(this,
            [this](){return actualMonitorHeight;},
            [this](int h){monitorHeight=h;if(active){beginGeometryChange();queueRelayout();}},
            [this](){DirectorSettings saved;
                     saved.setValue("director/monitorHeight",monitorHeight);},MonitorPreviewMin,MonitorPreviewMax);
        mainLayout->addWidget(monitorGrip);
        monitorPanel->setVisible(monitorsBox->isChecked());
        monitorGrip->setVisible(monitorsBox->isChecked());

        centralControls = new QWidget(this);
        auto *controlsLayout = new QVBoxLayout(centralControls);
        controlsLayout->setContentsMargins(0,0,0,0);
        controlsLayout->setSpacing(4);
        takePanel = new QWidget(centralControls);
        auto *takeRow = new QHBoxLayout(takePanel);
        takeRow->setContentsMargins(0,0,0,0);
        cutButton = new QPushButton("CUT", takePanel);
        autoButton = new QPushButton("AUTO", takePanel);
        cutButton->setToolTip("Instant cut (requires Studio Mode and no conflicting scene override)");
        autoButton->setToolTip("Take Preview to Program using OBS transition settings");
        cutButton->setStyleSheet("QPushButton{font-weight:bold;padding:5px;}");
        autoButton->setStyleSheet("QPushButton{font-weight:bold;padding:5px;}");
        takeRow->addWidget(cutButton, 1);
        takeRow->addWidget(autoButton, 1);
        controlsLayout->addWidget(takePanel);
        takePanel->hide(); // syncTransitions shows it in Studio Mode.

        auto *transitionRow = new QHBoxLayout();
        transitionBox = new QComboBox(centralControls);
        transitionBox->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        transitionBox->setMinimumWidth(55);
        durationBox = new QSpinBox(centralControls);
        durationBox->setRange(50, 20000);
        durationBox->setSingleStep(50);
        durationBox->setSuffix(" ms");
        durationBox->setKeyboardTracking(false);
        transitionRow->addWidget(transitionBox, 1);
        transitionRow->addWidget(durationBox);
        controlsLayout->addLayout(transitionRow);
        mainLayout->addWidget(centralControls);
        updateCentralControlsVisibility();
        controlMessage = new QLabel(this);
        controlMessage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        controlMessage->setWordWrap(true);
        controlMessage->setStyleSheet("font-size:11px;");
        controlMessage->hide();
        studioBox->setEnabled(false);
        cutButton->setEnabled(false);
        autoButton->setEnabled(false);
        transitionBox->setEnabled(false);
        durationBox->setEnabled(false);

        scrollArea = new QScrollArea(this);
        scrollArea->setWidgetResizable(true);
        scrollArea->setFrameShape(QFrame::NoFrame);
        scrollArea->setMinimumHeight(100);
        scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        auto *container = new QWidget();
        auto *workspace = new QVBoxLayout(container);
        workspace->setContentsMargins(3,3,3,3);
        workspace->setSpacing(6);
        workspace->setAlignment(Qt::AlignTop);
        workspace->setSizeConstraint(QLayout::SetMinimumSize);
        auto *sceneContainer=new QWidget(container);
        sceneContainer->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        sceneGrid = new QVBoxLayout(sceneContainer);
        sceneGrid->setContentsMargins(0,0,0,0);
        sceneGrid->setSpacing(gap);
        sceneGrid->setSizeConstraint(QLayout::SetMinimumSize);
        sceneGrid->setAlignment(Qt::AlignTop);
        workspace->addWidget(sceneContainer);
        sourceArea = new QWidget(container);
        sourceArea->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        auto *sourceLayout=new QVBoxLayout(sourceArea);
        sourceLayout->setContentsMargins(0,6,0,0);
        sourceLayout->setSpacing(3);
        sourceHeader=new QWidget(sourceArea);
        sourceHeader->setObjectName("directorSourceHeader");
        sourceHeader->setAttribute(Qt::WA_StyledBackground);
        sourceHeader->setStyleSheet("QWidget#directorSourceHeader{background:#353841;border-radius:3px;}");
        sourceHeaderLayout=new QGridLayout(sourceHeader);
        sourceHeaderLayout->setContentsMargins(3,2,3,2);
        sourceHeaderLayout->setHorizontalSpacing(6);
        sourceHeaderLayout->setVerticalSpacing(2);
        sourceHeaderLayout->setColumnStretch(0,1);
        sourcesTitle=new QLabel("Scene sources",sourceHeader);
        sourcesTitle->setStyleSheet("color:white;font-weight:normal;");
        sourcesTitle->setMinimumHeight(24);
        autoFollowControls=new QWidget(sourceHeader);
        auto *followLayout=new QHBoxLayout(autoFollowControls);
        followLayout->setContentsMargins(0,0,0,0);
        followLayout->setSpacing(3);
        autoFollow=new QCheckBox("Auto-follow",autoFollowControls);
        autoFollow->setChecked(true);
        autoFollow->setMinimumHeight(24);
        autoFollow->setToolTip("Follow Preview in Studio Mode; Program in Direct Mode.");
        followLayout->addWidget(autoFollow);
        autoFollowInfo=new QLabel(autoFollowControls);
        autoFollowInfo->setFixedSize(16,16);
        autoFollowInfo->setAlignment(Qt::AlignCenter);
        autoFollowInfo->setAccessibleName("Auto-follow and OBS scene swapping");
        // Static high-resolution icon, no GPU preview or extra timer.
        QPixmap infoPix(32,32);
        infoPix.fill(Qt::transparent);
        {
            QPainter painter(&infoPix);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.scale(2,2);
            QPen pen(QColor("#aebac5"),1.25);
            pen.setCapStyle(Qt::RoundCap);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QPointF(8,8),6.5,6.5);
            painter.drawPoint(QPointF(8,4.7));
            painter.drawLine(QPointF(8,7.2),QPointF(8,11.4));
        }
        infoPix.setDevicePixelRatio(2.0);
        autoFollowInfo->setPixmap(infoPix);
        autoFollowInfo->setToolTip(QStringLiteral(
            "<b>Auto-follow in Studio Mode</b><br>"
            "Follows the current Preview scene.<br><br>"
            "<b>OBS scene swapping ON:</b> after a normal transition between different scenes, "
            "Preview and Auto-follow usually return to the previous Program scene.<br>"
            "<b>OBS scene swapping OFF:</b> the newly transitioned scene stays in Preview.<br><br>"
            "To keep working with the newly transitioned scene, disable "
            "<b>Swap Preview/Program Scenes After Transitioning</b> "
            "in the OBS Studio Mode transition menu (three dots).<br><br>"
            "In Direct Mode, Auto-follow follows Program instead."));
        followLayout->addWidget(autoFollowInfo,0,Qt::AlignVCenter);
        autoFollowInfo->hide();
        protectSources=new QCheckBox("Protect Program",sourceHeader);
        protectSources->setChecked(true);
        protectSources->setMinimumHeight(24);
        protectSources->setToolTip("When checked, protect Program from Director source visibility actions during recording, streaming, Replay Buffer or Virtual Camera. Offline preparation stays editable. Native OBS, scripts and other plugins are not controlled. Scene takes remain available.");
        exclusiveSources=new QCheckBox("Exclusive",sourceHeader);
        exclusiveSources->setChecked(false);
        exclusiveSources->setMinimumHeight(24);
        exclusiveSources->setToolTip("Exclusive: showing an unpinned item hides other unpinned items in its scene. Gold pins keep independent visibility. Click an unpinned thumbnail to take it; eye/CUT/AUTO toggle. Enabling or pinning does not change the picture.");
        sceneTileBox=new QCheckBox("Scene tile",sourceHeader);
        sceneTileBox->setChecked(false);
        sceneTileBox->setMinimumHeight(24);
        sceneTileBox->setToolTip("Show the whole SCENE as the first tile in each open source panel. Select the scene or use CUT/AUTO to take its entire composition. Not affected by Exclusive. The blue pin controls the source panel.");
        sourceSize=new DirectorSizeButtons(sourceHeader,100,[this](int percent){
            if(!active) return;
            saveSourcePreferences();
            for(auto *panel:sourcePanels) panel->setPreviewHeight(presetHeight(percent,SourceBaseHeight));
            queueRelayout();
        });
        sourceLayout->addWidget(sourceHeader);
        layoutSourceHeader();
        sourceRowsContainer=new QWidget(sourceArea);
        sourceRowsContainer->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        sourceRows=new QVBoxLayout(sourceRowsContainer);
        sourceRows->setContentsMargins(0,0,0,0);
        sourceRows->setSpacing(5);
        sourceRows->setAlignment(Qt::AlignTop);
        sourceLayout->addWidget(sourceRowsContainer);
        workspace->addWidget(sourceArea);
        workspace->addStretch(1);
        scrollArea->setWidget(container);
        mainLayout->addWidget(scrollArea,1);
        connect(autoFollow,&QCheckBox::toggled,this,[this](bool){if(active){saveSourcePreferences();refreshSourcePanels();}});
        connect(protectSources,&QCheckBox::toggled,this,[this](bool){if(active)refreshSourcePanels();});
        connect(exclusiveSources,&QCheckBox::toggled,this,[this](bool){if(active){saveSourcePreferences();refreshSourcePanels();}});
        connect(sceneTileBox,&QCheckBox::toggled,this,[this](bool enabled){
            if(!active) return;
            // Cached hidden panels should not retain an unnecessary extra preview.
            if(!enabled) for(auto *panel:cachedPanels) panel->setIntegratedScene(false);
            saveSourcePreferences();
            refreshSourcePanels();
        });

        statusLabel = new QLabel("Waiting for OBS...");
        statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        statusLabel->setStyleSheet("font-size:11px;");
        mainLayout->addWidget(controlMessage);
        mainLayout->addWidget(statusLabel);

        refreshTimer = new QTimer(this);
        refreshTimer->setInterval(300);
        connect(refreshTimer, &QTimer::timeout, this, [this]() { refreshScenes(); });
        geometryTimer.setSingleShot(true);
        layoutTimer.setSingleShot(true);
        connect(&geometryTimer,&QTimer::timeout,this,[this](){endGeometryChange();});
        connect(&layoutTimer,&QTimer::timeout,this,[this](){performRelayout();});
        // A dock can move without changing its own local geometry (e.g. the
        // enclosing floating QDockWidget moves). Watch its ancestors too.
        qApp->installEventFilter(this);
        connect(scrollArea->verticalScrollBar(),&QScrollBar::valueChanged,this,[this](int){queuePreviewSync();});
        connect(scrollArea->horizontalScrollBar(),&QScrollBar::valueChanged,this,[this](int){queuePreviewSync();});

        connect(studioBox, &QCheckBox::toggled, this, [this](bool on) {
            if (!active || takePending || outputBusy())
                return;
            obs_frontend_set_preview_program_mode(on);
            refreshScenes();
        });
        connect(monitorsBox, &QCheckBox::toggled, this, [this](bool on) {
            DirectorSettings saved;
            saved.setValue("director/monitors", on);
            monitorPanel->setVisible(on);
            monitorGrip->setVisible(on);
            if (!on) {
                previewMonitor->stop();
                programMonitor->stop();
            }
            if (active)
                refreshScenes();
        });
        monitorsBox->setToolTip("Show Preview / Program monitors independently of Transitions.");
        transitionsBox->setToolTip("Show central transition controls. Tile CUT / AUTO remain available when hidden.");
        connect(transitionsBox,&QCheckBox::toggled,this,[this](bool on){
            DirectorSettings saved;
            saved.setValue("director/transitionsVisible",on);
            updateCentralControlsVisibility();
            if(active) refreshScenes();
        });
        connect(organizeButton, &QPushButton::clicked, this, [this]() { organizeGroups(); });
        connect(cutButton, &QPushButton::clicked, this, [this]() { take(true); });
        connect(autoButton, &QPushButton::clicked, this, [this]() { take(false); });
        connect(transitionBox, &QComboBox::activated, this, [this](int index) {
            selectTransition(transitionBox->itemText(index));
        });
        connect(durationBox, &QSpinBox::valueChanged, this, [this](int value) {
            if (transitionSettingsAvailable())
                obs_frontend_set_transition_duration(value);
        });

    }

    ~DirectorDock() override
    {
        if(qApp) qApp->removeEventFilter(this);
        stop();
    }

    void pauseForCollectionChange()
    {
        if(active) stop();
    }

    // CHANGING precedes the outgoing collection save in the normal OBS
    // collection switch path. Only restore CUT while the old frontend state
    // is still available and the output is no longer transitioning.
    void prepareForCollectionChange()
    {
        if(active && currentCollectionKey()==collectionKey && !outputBusy())
            releaseCut(true);
        pauseForCollectionChange();
    }

    // Called only for OBS's explicit rename event, before the queued start.
    // Do not infer a rename from UUID overlap: distinct collections may share IDs.
    void renameCollectionSettings()
    {
        const QString oldKey=collectionKey;
        const QString newKey=currentCollectionKey();
        if(oldKey.isEmpty() || newKey==oldKey) return;
        pauseForCollectionChange();
        DirectorSettings settings;
        settings.sync();
        if(settings.status()!=QSettings::NoError) {
            obs_log(LOG_ERROR,"Multiview Director: cannot read collection settings for rename.");
            return;
        }
        auto snapshot=[&](const QString &prefix) {
            QVariantMap values;
            settings.beginGroup(prefix);
            for(const auto &key:settings.allKeys()) values.insert(key,settings.value(key));
            settings.endGroup();
            return values;
        };
        const QVariantMap from=snapshot(oldKey), to=snapshot(newKey);
        if(settings.status()!=QSettings::NoError) {
            obs_log(LOG_ERROR,"Multiview Director: collection rename snapshot failed.");
            return;
        }
        // A unique journal keeps both sides even when the new name was used
        // in the past. Replace the active prefix in one atomic INI sync.
        const QString archive=QStringLiteral("collectionRenameBackup/")+QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings.setValue(archive+"/oldKey",oldKey);
        settings.setValue(archive+"/newKey",newKey);
        settings.setValue(archive+"/oldValues",from);
        settings.setValue(archive+"/newValues",to);
        settings.remove(newKey);
        for(auto it=from.cbegin();it!=from.cend();++it) settings.setValue(newKey+"/"+it.key(),it.value());
        settings.remove(oldKey);
        settings.sync();
        if(settings.status()!=QSettings::NoError)
            obs_log(LOG_ERROR,"Multiview Director: collection rename settings commit failed.");
        else
            obs_log(LOG_INFO,"Multiview Director: collection settings renamed; previous values archived.");
    }

    void start()
    {
        if (!active)
            loadGroups();
        active = true;
        organizeButton->setEnabled(true);
        refreshScenes();
        refreshTimer->start();
    }

    void clearGrid()
    {
        clearLayout();
        for (auto *tile : tiles)
            delete tile;
        tiles.clear();
        groupTiles.clear();
        for(const auto &entry:sceneCatalog) obs_source_release(entry.source);
        sceneCatalog.clear();
        groupingDirty = true;
        layoutSignature.clear();
    }

    void stop()
    {
        active = false;
        updateAutoFollowHint(false);
        geometryTimer.stop();
        layoutTimer.stop();
        controlMessage->clear();
        controlMessage->hide();
        finishLocalFades(true);
        clearSourcePanels();
        protectSources->setChecked(true);
        updateProtectionIndicator();
        organizeButton->setEnabled(false);
        refreshTimer->stop();
        releaseCut(false);
        takePending = false;
        transitionSavePending=false;
        previewMonitor->stop();
        programMonitor->stop();
        studioBox->setEnabled(false);
        cutButton->setEnabled(false);
        autoButton->setEnabled(false);
        transitionBox->setEnabled(false);
        durationBox->setEnabled(false);
        clearGrid();
        LivePreview::setGeometryPaused(false);
    }

    void queueSelectionRefresh() {
        if(!active || selectionRefreshPending) return;
        selectionRefreshPending=true;
        QTimer::singleShot(0,this,[this](){
            selectionRefreshPending=false;
            if(!active) return;
            if(LivePreview::isGeometryPaused()) {
                geometryTimer.stop();
                LivePreview::setGeometryPaused(false);
                layoutTimer.stop();
            }
            refreshScenes();
            queueRelayout();
        });
    }

    void refreshScenes()
    {
        if (!active)
            return;
        // OBS can change the name before it finishes clearing/reloading scenes.
        if(currentCollectionKey()!=collectionKey) return;
        updateTake();
        finishLocalFades();
        // Ask OBS to save the restored settings only after ALL our temporary
        // transitions have been removed. Never force a save during teardown.
        if(transitionSavePending && !takePending && localFades.isEmpty() && !outputBusy()) {
            transitionSavePending=false;
            obs_frontend_save();
        }
        obs_frontend_source_list scenes = {};
        obs_frontend_get_scenes(&scenes);
        QList<obs_source_t *> sources;
        QStringList names;
        for (size_t i = 0; i < scenes.sources.num; ++i) {
            obs_source_t *source = scenes.sources.array[i];
            if (!source)
                continue;
            sources.append(source);
            names.append(QString::fromUtf8(obs_source_get_name(source)));
        }
        // The native catalog is independent of the number of group tiles.
        bool rebuild = sources.size() != sceneCatalog.size();
        if (!rebuild) {
            for (qsizetype i = 0; i < sources.size(); ++i) {
                if (sceneCatalog.at(i).source != sources.at(i) || sceneCatalog.at(i).name != names.at(i)) {
                    rebuild = true;
                    break;
                }
            }
        }
        if (rebuild) {
            clearGrid();
            for(qsizetype i=0;i<sources.size();++i) {
                auto *ref=obs_source_get_ref(sources.at(i));
                if(ref) sceneCatalog.append(SceneRecord{ref,names.at(i)});
            }
        }
        obs_frontend_source_list_free(&scenes);

        reconcileGroups();
        layoutSourceHeader();
        if(!LivePreview::isGeometryPaused() || groupingDirty) relayoutTiles();
        refreshSourcePanels();
        bool studioMode = obs_frontend_preview_program_mode_active();
        obs_source_t *program = obs_frontend_get_current_scene();
        obs_source_t *preview = studioMode ? obs_frontend_get_current_preview_scene() : nullptr;
        {
            const QSignalBlocker block(studioBox);
            studioBox->setChecked(studioMode);
        }
        syncTransitions();
        if (monitorsBox->isChecked()) {
            if(!studioMode && !previewMonitor->isHidden()) {
                previewMonitor->stop();
                previewMonitor->hide();
            } else if(studioMode && previewMonitor->isHidden()) {
                previewMonitor->show();
            }
            if(!LivePreview::isGeometryPaused()) resizeMonitors();
            if(studioMode) {
                previewMonitor->setPreviewSource(preview);
                previewMonitor->updateMonitor(preview, "No scene");
                previewMonitor->syncDisplay();
            }
            programMonitor->updateMonitor(program, "No scene");
            programMonitor->syncDisplay();
        }
        for (auto *tile : tiles) {
            tile->updateState(tile->getSource() == program, studioMode && tile->getSource() == preview,tileAppearance);
            const bool canTake=studioMode || tile->getSource()!=program;
            tile->setQuickAvailability(canTake,cutButton->isEnabled(),autoButton->isEnabled());
            tile->syncDisplay();
        }
        for(auto *panel:sourcePanels) {
            panel->updateIntegratedState(studioMode,panel->getScene()==program,
                studioMode && panel->getScene()==preview,cutButton->isEnabled(),autoButton->isEnabled());
        }
        if (program)
            obs_source_release(program);
        if (preview)
            obs_source_release(preview);
        updateStatus(studioMode);
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if(active && !settlingGeometry && (event->type()==QEvent::Resize || event->type()==QEvent::Move || event->type()==QEvent::ParentChange)) {
            auto *widget=qobject_cast<QWidget *>(object);
            if(widget && (widget==this || widget->isAncestorOf(this))) {
                if(QApplication::mouseButtons().testFlag(Qt::LeftButton)) beginGeometryChange();
                if(event->type()!=QEvent::Move) queueRelayout();
                else if(!LivePreview::isGeometryPaused()) queuePreviewSync();
            } else if(object==scrollArea->viewport() && event->type()==QEvent::Resize) {
                queueRelayout();
            }
        }
        return QWidget::eventFilter(object, event);
    }
};

// OBS frontend lifecycle retained from V003.
static QPointer<DirectorDock> directorDock;
static bool obsReady = false;
static bool obsExiting = false;
static quint64 collectionStartGeneration=0;

static void queueCollectionStart()
{
    const auto generation=++collectionStartGeneration;
    if(!directorDock || !obsReady || obsExiting) return;
    QTimer::singleShot(0,directorDock.data(),[generation](){
        if(generation!=collectionStartGeneration || !directorDock || !obsReady || obsExiting) return;
        directorDock->start();
    });
}

static void frontendEvent(enum obs_frontend_event event, void *)
{
    if (event == OBS_FRONTEND_EVENT_EXIT) {
        obsExiting = true;
        ++collectionStartGeneration;
        if (directorDock)
            directorDock->stop();
        return;
    }
    if (!directorDock || obsExiting)
        return;
    switch (event) {
    case OBS_FRONTEND_EVENT_FINISHED_LOADING:
        obsReady = true;
        directorDock->start();
        break;
    case OBS_FRONTEND_EVENT_SCENE_CHANGED:
    case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
    case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
    case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
    case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
    case OBS_FRONTEND_EVENT_STREAMING_STARTED:
    case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
    case OBS_FRONTEND_EVENT_RECORDING_STARTED:
    case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
    case OBS_FRONTEND_EVENT_REPLAY_BUFFER_STARTED:
    case OBS_FRONTEND_EVENT_REPLAY_BUFFER_STOPPED:
    case OBS_FRONTEND_EVENT_VIRTUALCAM_STARTED:
    case OBS_FRONTEND_EVENT_VIRTUALCAM_STOPPED:
    case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
        directorDock->queueSelectionRefresh();
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
        ++collectionStartGeneration;
        directorDock->prepareForCollectionChange();
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
        // Rename in OBS also reloads scenes, sometimes without CHANGING.
        // Release all native scene refs before OBS checks for orphan sources.
        ++collectionStartGeneration;
        directorDock->pauseForCollectionChange();
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
        directorDock->pauseForCollectionChange();
        // OBS emits RENAMED after CHANGED. Defer loading the new key until
        // the rename event has transferred the settings in the same GUI turn.
        queueCollectionStart();
        break;
    case OBS_FRONTEND_EVENT_SCENE_COLLECTION_RENAMED:
        if(obsReady) {
            ++collectionStartGeneration;
            directorDock->renameCollectionSettings();
            queueCollectionStart();
        }
        break;
    default:
        break;
    }
}

bool obs_module_load(void)
{
    obsReady = false;
    obsExiting = false;
    ++collectionStartGeneration;
    if (!initializeDirectorSettings())
        return false;
    directorDock = new DirectorDock();
    if (!obs_frontend_add_dock_by_id("obs_multiview_director", "Multiview Director", directorDock.data())) {
        delete directorDock.data();
        directorDock = nullptr;
        return false;
    }
    obs_frontend_add_event_callback(frontendEvent, nullptr);
    obs_log(LOG_INFO, "Multiview Director 0.15.0-beta.1 (V015.2) loaded");
    return true;
}

void obs_module_unload(void)
{
    ++collectionStartGeneration;
    if (directorDock)
        directorDock->stop();
    if (!obsExiting) {
        obs_frontend_remove_event_callback(frontendEvent, nullptr);
        obs_frontend_remove_dock("obs_multiview_director");
    }
    directorDock = nullptr;
    obs_log(LOG_INFO, "Multiview Director 0.15.0-beta.1 (V015.2) unloaded");
}
