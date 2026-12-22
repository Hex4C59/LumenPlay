/*
 * @file 	show.cpp
 * @date 	2018/01/22 23:07
 *
 * @author 	itisyang
 * @Contact	itisyang@gmail.com
 *
 * @brief 	显示控件
 * @note
 */


#include <QDebug>
#include <QVBoxLayout>

#include "show.h"
#include "ui_show.h"
#include "videoglwidget.h"

#include "common/globalhelper.h"
#include "playback/videoctl.h"
#include "ui/playlist/playlist.h"

#pragma execution_character_set("utf-8")

Show::Show(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::Show),
    m_pGLWidget(nullptr),
    m_stActionGroup(this),
    m_stMenu(this)
{
    ui->setupUi(this);

    //加载样式
    setStyleSheet(GlobalHelper::GetQssStr("://res/qss/show.css"));
    setAcceptDrops(true);
    setAttribute(Qt::WA_StyledBackground);
    this->setMouseTracking(true);

    // 使用原生 QOpenGLWidget 铺满显示区，按物理像素自算高 DPI 等比视口。
    ui->label->hide();
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_pGLWidget = new VideoGLWidget(this);
    layout->addWidget(m_pGLWidget);

    m_stActionGroup.addAction("全屏");
    m_stActionGroup.addAction("暂停");
    m_stActionGroup.addAction("停止");

    m_stMenu.addActions(m_stActionGroup.actions());
}

Show::~Show()
{
    VideoCtl::ClearFrameCallback();
    delete ui;
}

bool Show::Init()
{
    if (ConnectSignalSlots() == false)
    {
        return false;
    }

    if (auto *pCtl = VideoCtl::GetInstance())
    {
        VideoGLWidget *glWidget = m_pGLWidget;
        pCtl->SetFrameCallback([glWidget](VideoFramePtr frame) {
            if (glWidget)
            {
                glWidget->PresentFrame(std::move(frame));
            }
        });
    }

    return true;
}

void Show::OnFrameDimensionsChanged(int nFrameWidth, int nFrameHeight)
{
    qDebug() << "Show::OnFrameDimensionsChanged" << nFrameWidth << nFrameHeight;
}

void Show::dragEnterEvent(QDragEnterEvent *event)
{
    if (event == nullptr || event->mimeData() == nullptr || !event->mimeData()->hasUrls())
    {
        event->ignore();
        return;
    }

    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls)
    {
        const QString strFileName = url.toLocalFile();
        if (Playlist::IsSupportedMedia(strFileName))
        {
            event->acceptProposedAction();
            return;
        }
    }
    event->ignore();
}

void Show::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
}

void Show::keyReleaseEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_Return://全屏
        emit SigFullScreen();
        event->accept();
        break;
    case Qt::Key_Escape://退出全屏
        emit SigExitFullScreen();
        event->accept();
        break;
    case Qt::Key_Left://后退5s
        emit SigSeekBack();
        event->accept();
        break;
    case Qt::Key_Right://前进5s
        emit SigSeekForward();
        event->accept();
        break;
    case Qt::Key_Up://增加音量
        emit SigAddVolume();
        event->accept();
        break;
    case Qt::Key_Down://减少音量
        emit SigSubVolume();
        event->accept();
        break;
    case Qt::Key_Space://播放/暂停
        emit SigPlayOrPause();
        event->accept();
        break;

    default:
        QWidget::keyReleaseEvent(event);
        break;
    }
}

// void Show::contextMenuEvent(QContextMenuEvent* event)
// {
//     //m_stMenu.exec(event->globalPos());
//     qDebug() << "Show::contextMenuEvent";
// }
void Show::mousePressEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::RightButton)
    {
        emit SigShowMenu();
    }

    QWidget::mousePressEvent(event);
}

void Show::OnDisplayMsg(QString strMsg)
{
	qDebug() << "Show::OnDisplayMsg " << strMsg;
}

void Show::OnPlay(QString strFile)
{
    if (auto *pCtl = VideoCtl::GetInstance())
    {
        pCtl->StartPlay(strFile);
    }
}

void Show::OnStopFinished()
{
    if (m_pGLWidget)
    {
        m_pGLWidget->Clear();
    }
}


void Show::OnTimerShowCursorUpdate()
{
    //qDebug() << "Show::OnTimerShowCursorUpdate()";
    //setCursor(Qt::BlankCursor);
}

void Show::OnActionsTriggered(QAction *action)
{
    QString strAction = action->text();
    if (strAction == "全屏")
    {
        emit SigFullScreen();
    }
    else if (strAction == "停止")
    {
        emit SigStop();
    }
    else if (strAction == "暂停" || strAction == "播放")
    {
        emit SigPlayOrPause();
    }
}

bool Show::ConnectSignalSlots()
{
	QList<bool> listRet;
	bool bRet;

	bRet = connect(this, &Show::SigPlay, this, &Show::OnPlay);
    listRet.append(bRet);

    timerShowCursor.setInterval(2000);
    bRet = connect(&timerShowCursor, &QTimer::timeout, this, &Show::OnTimerShowCursorUpdate);
    listRet.append(bRet);

    connect(&m_stActionGroup, &QActionGroup::triggered, this, &Show::OnActionsTriggered);

	for (bool bReturn : listRet)
	{
		if (bReturn == false)
		{
			return false;
		}
	}

	return true;
}

void Show::dropEvent(QDropEvent *event)
{
    if (event == nullptr || event->mimeData() == nullptr || !event->mimeData()->hasUrls())
    {
        event->ignore();
        return;
    }

    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl &url : urls)
    {
        const QString strFileName = url.toLocalFile();
        if (Playlist::IsSupportedMedia(strFileName))
        {
            event->acceptProposedAction();
            emit SigOpenFile(strFileName);
            return;
        }
    }
    event->ignore();
}
