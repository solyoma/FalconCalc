#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QString>
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    #include <QStringRef>
#endif
#include <QSettings>
#include <QTimer>
#include <QClipboard>
#include <QtGui>
#include <QMessageBox>
#include <QFontDialog>
#include <QTextDocument>

#include <vector>

// DEBUG
#include <QtDebug>

#include "SmartStringQt.h"

using namespace SmString;

#include "LongNumber.h"
using namespace LongNumber;

#include "calculate.h"
using namespace FalconCalc;

#include "FalconCalcQt.h"

#include "AboutDialog.h"
#include "VariablesFunctionsDialog.h"
#include "HistoryDialog.h"
#include "HistoryOptions.h"
#include "HelpDialog.h"
#include "FCSettings.h"
#include "schemes.h"
#include "LocaleDlg.h"
#include "ModernDialog.h"

// DEBUG
//#ifdef _WIN32
//	#include <windows.h>
//	#include "resource.h"			
//#endif
// /DEBUG

//#ifdef NothingImportant
#ifdef _DEBUG
#include <QFile>
#include <QTextStream>
static void __SaveStyle(QString styleName)
{
	QFile of(styleName + ".sty");
	of.open(QIODevice::WriteOnly);
	QTextStream ofs(&of);
	ofs << ((QApplication*)(QApplication::instance()))->styleSheet() << "\n";
}
#else
	#define __SaveStyle(a) 
#endif
//#endif

// in calulate.h/cpp : FalconCalc::LittleEngine* lengine = nullptr;

const QString STATE_VER_STRING = QString(STATE_ID_STRING);
const QString DAT_VER_STRING = QString(DAT_ID_STRING);
								 // program version these must be kept synchronized
const QString VERSION_STRING_QT = QString(VERSION_STRING);

//------------------------ FalconCalcQt --------------

const QString FalconCalcQt_HIST_FILE= FalconCalc_Hist_File;
const QString FalconCalcQt_DAT_FILE = FalconCalc_Dat_File;
const QString FalconCalcQt_STATE_FILE = FalconCalc_State_File;

FalconCalcQt::FalconCalcQt(QWidget *parent)  : QMainWindow(parent)
{
    ui.setupUi(this);
#ifdef _DEBUG
	setWindowTitle(windowTitle() + " - Debug");
#endif

	_SetupFramelessWindow();
	FCSettings::Init();

// make mode selection actions exclusive
	QActionGroup* actionGroup = new QActionGroup(this);
	actionGroup->setExclusive(true);
	// actionGroup->addAction(ui.actionSystemMode); // select light or dark, depending on system display theme no reliable method
	actionGroup->addAction(ui.actionLightMode);
	actionGroup->addAction(ui.actionDarkMode);
	actionGroup->addAction(ui.actionBlackMode);
	actionGroup->addAction(ui.actionBlueMode);
		// same for variables and functions
	actionGroup = new QActionGroup(this);
	actionGroup->setExclusive(true);
	actionGroup->addAction(ui.actionEditVars);
	actionGroup->addAction(ui.actionEditFunc);
	lengine = new LittleEngine;
	lengine->displayFormat.useNumberPrefix = ui.chkHexPrefix->isChecked();
	lengine->displayFormat.strThousandSeparator = " "_ss;
	lengine->displayFormat.displWidth = LongNumber::MaxAllowedDigits - 3;

	_schemeVector = new FSchemeVector();	// with color schemes light, dark, black and blue
	_LoadState();

	_LoadHistory();

	// put window to the middle of the screen
	move(QGuiApplication::primaryScreen()->availableGeometry().center() - rect().center());

	lengine->ssNameOfDatFile = SmartString(FCSettings::homePath +  FalconCalcQt_DAT_FILE);
	try
	{
		lengine->LoadUserData();	// may throw because of many errors
	}
	catch (...)
	{
		;
	}

	_watchdogTimer.setInterval(_watchTimeout*1000);

	for (int i = 0; i < 4; ++i)
	{
		_varColWidths[0][i] =
			_varColWidths[1][i] = 100;
	}

	connect(this, &FalconCalcQt::_StopTimer, &_watchdogTimer, &QTimer::stop);
	connect(this, SIGNAL(_StartTimer()), &_watchdogTimer, SLOT(start()) );
	connect(&_watchdogTimer, &QTimer::timeout, this, &FalconCalcQt::_watchdogTimerSlot);
	emit _StartTimer();
}

FalconCalcQt::~FalconCalcQt()     
{
	lengine->SaveUserData();
	_SaveState();
	_SaveHistory();
	delete lengine;
	delete _schemeVector;
}

void FalconCalcQt::_SetupFramelessWindow()
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    // create a custom menu bar and add the actions from the original menu bar to it
    QWidget *pMenuWidget = ui.menuWidget;
    //	pMenuWidget->setFixedHeight(menuBar()->height());
    //	pMenuWidget->setFixedWidth(width()-20);
    QMenuBar* pMenu = new QMenuBar(ui.menuWidget);

    pMenu->setNativeMenuBar(false);     // ??
    pMenu->setSizePolicy(
        QSizePolicy::Minimum,
        QSizePolicy::Preferred);

    for (QAction* a : menuBar()->actions())
        pMenu->addAction(a);

    menuBar()->clear();
    // also create custom minimize and close buttons
    _pBtnMin = new QToolButton(pMenuWidget);
    _pBtnMin->setText("_");
    //_pBtnMin->setFixedWidth(20);

    _pBtnClose = new QToolButton(pMenuWidget);
    _pBtnClose->setText("×");
    //_pBtnClose->setFixedWidth(20);

    connect(_pBtnMin, &QToolButton::clicked,
            this, &QWidget::showMinimized);

    connect(_pBtnClose, &QToolButton::clicked,
            this, &QWidget::close);
    // add these to widget layout
    QHBoxLayout* layoutMenu = new QHBoxLayout(pMenuWidget);
    layoutMenu->setContentsMargins(0, 0, 0, 0);
    layoutMenu->addWidget(pMenu, 1);

    layoutMenu->addStretch(1);
    layoutMenu->addWidget(_pBtnMin);
    layoutMenu->addWidget(_pBtnClose);
}

void FalconCalcQt::showEvent(QShowEvent * event)
{
    if (!_bAlreadyShown)
    {
#ifndef _MSC_VER
		//if (_actScheme == Scheme::schSystem)
		//{
		//	_actScheme = Scheme::schLight;
		//	_actScheme = Scheme::schSystem;
		//}
#endif
        hDecOptionsHeight = ui.frmDecimal->height();
        hHexOptionsHeight = ui.gbHexOptions->height();
		if (!_decOpen)
			on_btnOpenCloseDecOptions_clicked();
		if (!_hexOpen)
			on_btnOpenCloseHexOptions_clicked();

        QLayout *pbLayout = ui.menuWidget->layout();
        pbLayout->invalidate();
        pbLayout->activate();
        ui.menuWidget->updateGeometry();

    // DEBUG
         //for (int i = 0; i < pbLayout->count(); ++i)
         //{
         //    QLayoutItem *item = pbLayout->itemAt(i);
         //    if (item->widget())
         //    {
         //        qDebug() << "widget " << item->widget() << item->geometry();
         //    	if (item->widget()->actions().size())
         //    	{
         //    		for (int i =0; i < item->widget()->actions().size(); ++i)
         //    		{
         //    			QAction* a = item->widget()->actions()[i];
         //    			qDebug() << "  action " << a->text() << " geometry: "
         //    				<< dynamic_cast<QMenuBar*>(item->widget())->actionGeometry(a);
         //    		}
         //    	}
         //    } else if (item->layout())
         //    {
         //        qDebug() << "recurse into layout"; // recurse into sub-layout
         //    }
         //}
	// /DEBUG

//#ifdef _WIN32
//		static bool iconSet = false;
//		if (!iconSet) {
//			HWND hwnd = reinterpret_cast<HWND>(this->winId());
//			HICON hBig = reinterpret_cast<HICON>(LoadImage(GetModuleHandle(NULL),
//				MAKEINTRESOURCE(IDI_MAIN_ICON),
//				IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR | LR_SHARED));
//			HICON hSmall = reinterpret_cast<HICON>(LoadImage(GetModuleHandle(NULL),
//				MAKEINTRESOURCE(IDI_MAIN_ICON),
//				IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR | LR_SHARED));
//			if (hBig)  SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hBig);
//			if (hSmall) SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hSmall);
//			iconSet = true;
//		}
//#endif
// /DEBUG
		_borderWidth = geometry().left() - pos().x(),
		_titleBarHeight = frameGeometry().height() - geometry().height() - 2 * _borderWidth;
	}
	if (isVisible())
	{
		_bAlreadyShown = true;
		ui.cbInfix->setFocus();
	}
}

void FalconCalcQt::_EnableMyTimer(bool enable)
{
    if (enable)
        emit _StartTimer();
    else
        emit _StopTimer();
}

int FalconCalcQt::_GetVersion(QStringRef s)	const // format "Vx.y.z
{
    if (s[0] != QChar('V'))
        return _version;
    int i1 = s.indexOf('.', 1),
        i2 = s.indexOf('.', i1 + 1);
    return (s.mid(1, i1 - 1).toInt() << 16) +
           (s.mid(i1+1, i2-i1 - 1).toInt() << 8) +
           (s.mid(i2+1).toInt());
}

/*=============================================================
 * TASK   :	override paint event to have thick border around the main window
 * PARAMS :
 * EXPECTS: setAttribute(Qt::WA_TranslucentBackground); was called in constructor
 *          setWindowFlags(Qt::FramelessWindowHint); was called in constructor
 *			border width = 4px
 *			corner radius = 10px
 * GLOBALS:
 * RETURNS:
 * REMARKS:
 *------------------------------------------------------------*/
//void FalconCalcQt::paintEvent(QPaintEvent* event)
//{
//	return;
//	QPainter p(this);
//	p.setRenderHint(QPainter::Antialiasing);
//
//
//	QColor bckColor = _schemeVector->SchemeFor(_actScheme)[0],
//		   penColor = _schemeVector->SchemeFor(_actScheme)[29];
//	p.setPen(QPen(penColor, 4));
//	p.setBrush(bckColor);
//
//	QRect r = rect(), r1 = r.adjusted(-2,-2,2,2);
//	p.drawRoundedRect(rect().adjusted(-2, -2, 2, 2), 12, 12);
//}

/*=============================================================
 * TASK   :	when the main window moves if there are open 
 *			history or variable window coupled with it it will move
 *			those too
 * PARAMS :	e:
 * EXPECTS:
 * GLOBALS:
 * RETURNS:
 * REMARKS:
 *------------------------------------------------------------*/
void FalconCalcQt::moveEvent(QMoveEvent* e)
{
	if (_busy)
		return;

	if (_pHist && _histDialogSnapped)
	{
		++_busy;

		int x0 = e->oldPos().x(), y0 = e->oldPos().y(), 
			x = e->pos().x(), y = e->pos().y(), 
			xh0 = _pHist->frameGeometry().left(), yh0 = _pHist->frameGeometry().top(),
			dx = x - x0, dy = y - y0;

		//qDebug("main: (%d, %d)->(%d, %d), delta (%d,%d)", x0, y0, x, y, dx, dy);
		//qDebug(" hist: (%d, %d)->(%d, %d), delta (%d,%d)", xh0, yh0, xh0 + dx, yh0 + dy, dx, dy);

		_pHist->move(xh0 + dx, yh0 + dy);

		//int xh = _pHist->frameGeometry().left(), yh = _pHist->frameGeometry().top();
		//qDebug("    moved hist: (%d, %d)", xh, yh);
		//_pHist->move(_pHist->geometry().left() + e->pos().x() - e->oldPos().x(), _pHist->geometry().top() + e->pos().y() - e->oldPos().y());
		--_busy;
	}
	if (_pVF && _varfuncDialogSnapped)
	{
		++_busy;

		int x0 = e->oldPos().x(), y0 = e->oldPos().y(), 
			x = e->pos().x(), y = e->pos().y(), 
			xh0 = _pVF->frameGeometry().left(), yh0 = _pVF->frameGeometry().top(),
			dx = x - x0, dy = y - y0;

		_pVF->move(xh0 + dx, yh0 + dy);
		--_busy;
	}
}

void FalconCalcQt::mousePressEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
		dragPos = event->globalPos() - frameGeometry().topLeft();
}

void FalconCalcQt::mouseMoveEvent(QMouseEvent* event)
{
	if (event->buttons() & Qt::LeftButton)
		move(event->globalPos() - dragPos);
}

void FalconCalcQt::on_actionPasteAfter_triggered()
{
	QString qs = ui.cbInfix->currentText()+QGuiApplication::clipboard()->text();
	ui.cbInfix->setCurrentText(qs);
	ui.cbInfix->setFocus();
}

void FalconCalcQt::_SlotHistClosing()
{
	ui.actionEditHist->setChecked(false);
	if (_pHist)
	{
		disconnect(_pHist, &HistoryDialog::SignalSelection, this, &FalconCalcQt::_SlotDataFromHistory);
		disconnect(_pHist, &HistoryDialog::SignalRemoveHistLine, this, &FalconCalcQt::_SlotRemoveHistLine);
		disconnect(_pHist, &HistoryDialog::SignalClearHistory, this, &FalconCalcQt::_SlotClearHistory);
		disconnect(_pHist, &HistoryDialog::SignalHistClose, this, &FalconCalcQt::_SlotHistClosing);
		disconnect(_pHist, &HistoryDialog::SignalHistOptions, this, &FalconCalcQt::_SlotHistOptions);
		disconnect(_pHist, &HistoryDialog::SignalHistMoved, this, &FalconCalcQt::_SlotHistMoved);
		delete _pHist;
		_pHist = nullptr;
	}
}

void FalconCalcQt::on_actionEditHist_triggered()
{
	if (_pHist)		// then hide
	{
		_SlotHistClosing();
	}
	else			// create and show history dialog
	{
		ModernDialogParams params;
		params.text = tr("FalconCalc - History");
		params.isResizable = true;
		_pHist = new HistoryDialog(_slHistory, params, this);
		_PlaceWidget(*_pHist, Placement::pmBottom);
		ui.actionEditHist->setChecked(true);
		connect(_pHist, &HistoryDialog::SignalSelection		, this, &FalconCalcQt::_SlotDataFromHistory);
		connect(_pHist, &HistoryDialog::SignalRemoveHistLine, this, &FalconCalcQt::_SlotRemoveHistLine );
		connect(_pHist, &HistoryDialog::SignalClearHistory	, this, &FalconCalcQt::_SlotClearHistory);
		connect(_pHist, &HistoryDialog::SignalHistClose			, this, &FalconCalcQt::_SlotHistClosing);
		connect(_pHist, &HistoryDialog::SignalHistOptions	, this, &FalconCalcQt::_SlotHistOptions);
		connect(_pHist, &HistoryDialog::SignalHistMoved			, this, &FalconCalcQt::_SlotHistMoved);
		_pHist->show();
		_histDialogSnapped = true;
	}
	this->activateWindow();		// get the focus back
	this->raise();
	ui.cbInfix->setFocus();
}

void FalconCalcQt::_SlotVarsFuncsClosing()
{
	if (_pVF)
	{
		disconnect(_pVF, &VariablesFunctionsDialog::finished, this, &FalconCalcQt::_SlotVarsFuncsFinished);
		disconnect(_pVF, &VariablesFunctionsDialog::SignalVarFuncClose, this, &FalconCalcQt::_SlotVarsFuncsClosing);
		disconnect(_pVF, &VariablesFunctionsDialog::SignalTabChange, this, &FalconCalcQt::_SlotVarTabChanged);
		disconnect(this, &FalconCalcQt::_SignalSelectTab, _pVF, &VariablesFunctionsDialog::SlotSelectTab);
		disconnect(this, &FalconCalcQt::_SignalSetColWidths, _pVF, &VariablesFunctionsDialog::SlotSetColWidths);
		disconnect(_pVF, &VariablesFunctionsDialog::SignalVarFuncMoved, this, &FalconCalcQt::_SlotVarFuncMoved);
		disconnect(_pVF, &VariablesFunctionsDialog::SignalTableDoubleClicked, this, &FalconCalcQt::_SlotVarFuncTableDoubleClicked);
		//		disconnect(_pVF, &VariablesFunctionsDialog::SignalVarFuncSaved, this, &FalconCalcQt::_SlotVarFuncSaved);
		delete _pVF;
		_pVF = nullptr;
	}
	_actTab = -1;
	ui.actionEditFunc->setChecked(false);
	ui.actionEditVars->setChecked(false);
}

void FalconCalcQt::_SlotVarsFuncsFinished(int result)
{
	_SlotVarsFuncsClosing();
}

void FalconCalcQt::_SlotVarFuncMoved()
{
	if (_busy)
		return;

	_varfuncDialogSnapped = false;
}

void FalconCalcQt::_EditVarsCommon(int which)
{
	if (_pVF)	
	{
		if (which != _actTab)	// either tab change
		{
			_actTab = which;
			emit _SignalSelectTab(which);
		}
		else					// or close
		{
			_SlotVarsFuncsClosing();
		}
	}
	else
	{
		ModernDialogParams params;
		params.isResizable = true;
		params.text = tr("FalconCalc - Variables & Functions");
		_pVF = new VariablesFunctionsDialog(which, params, this);
		connect(_pVF, &VariablesFunctionsDialog::finished, this, &FalconCalcQt::_SlotVarsFuncsFinished);
		connect(_pVF, &VariablesFunctionsDialog::SignalVarFuncClose, this, &FalconCalcQt::_SlotVarsFuncsClosing);
		connect(_pVF, &VariablesFunctionsDialog::SignalTabChange, this, &FalconCalcQt::_SlotVarTabChanged);
		connect(this, &FalconCalcQt::_SignalSelectTab, _pVF, &VariablesFunctionsDialog::SlotSelectTab);
		connect(this, &FalconCalcQt::_SignalSetColWidths, _pVF, &VariablesFunctionsDialog::SlotSetColWidths);
		connect(_pVF, &VariablesFunctionsDialog::SignalVarFuncMoved, this, &FalconCalcQt::_SlotVarFuncMoved);
		connect(_pVF, &VariablesFunctionsDialog::SignalTableDoubleClicked, this, &FalconCalcQt::_SlotVarFuncTableDoubleClicked);
		//connect(_pVF, &VariablesFunctionsDialog::SignalVarFuncSaved, this, &FalconCalcQt::_SlotVarFuncSaved);
		_actTab = which;
		ui.actionEditFunc->setChecked(which);
		ui.actionEditVars->setChecked(!which);
		++_busy;
		_PlaceWidget(*_pVF, Placement::pmRight);
		_varfuncDialogSnapped = true;

		_pVF->show();
		--_busy;
	}
	this->activateWindow();		// get the focus back
	this->raise();
	ui.cbInfix->setFocus();
}

void FalconCalcQt::on_actionEditVars_triggered()
{
	_EditVarsCommon(0);
}

void FalconCalcQt::on_actionEditFunc_triggered()
{
	_EditVarsCommon(1);
}

void FalconCalcQt::on_actionClearHistory_triggered()
{
	if (QMessageBox::question(this, tr("FalconCalc - Question"), tr("This will remove the whole of history.\nAre you sure?")) == QMessageBox::Yes)
	{
		_slHistory.clear();
		if (_pHist)
			_pHist->Clear();
	}
}

void FalconCalcQt::on_actionEnglish_triggered()
{
	ui.actionHungarian->setChecked(false);
	_appLanguage = AppLanguage::lanEng;
	QMessageBox::warning(this, tr("FalconCalc"), tr("Restart the program to change the language!"));
}

void FalconCalcQt::on_actionHex_triggered()
{
    on_btnOpenCloseHexOptions_clicked();
}
void FalconCalcQt::on_actionHistOptions_triggered()
{
	HistOptionData hoData;

	hoData.watchTimeout  = _watchTimeout;
	hoData.maxHistDepth  = _maxHistDepth;
	hoData.historySorted = _historySorted;
	hoData.minCharLength = _minCharLength;
	hoData.params.hasTitleBar = false;

	HistoryOptions *pHistOpt = new HistoryOptions(hoData, this);
	pHistOpt->setModal(true);
	if (pHistOpt->exec())	// then hoData may be changed
	{
		emit _StopTimer();

		_watchTimeout  = hoData.watchTimeout;
		_maxHistDepth  = hoData.maxHistDepth;
		_historySorted = hoData.historySorted;
		_minCharLength = hoData.minCharLength;

		if ((int)_maxHistDepth < _slHistory.size())
		{
			do
				_slHistory.pop_back();
			while ((int)_maxHistDepth < _slHistory.size());
		}
		if (_pHist)
			_pHist->SetList(_slHistory);
		_watchdogTimer.setInterval(hoData.watchTimeout*1000);
		emit _StartTimer();
	}
	delete pHistOpt;
}

void FalconCalcQt::on_actionHungarian_triggered()
{
	ui.actionEnglish->setChecked(false);
	_appLanguage = AppLanguage::lanHun;
	QMessageBox::warning(this, tr("FalconCalc"), tr("Restart the program to change the language!"));
}

void FalconCalcQt::on_actionDec_triggered()
{
    on_btnOpenCloseDecOptions_clicked();
}

void FalconCalcQt::on_actionSetLocale_triggered()
{
	LocaleDlg* pdlg = new LocaleDlg(this);
	if(pdlg->exec())
	{
		setLocale(pdlg->GetNewLocale());
	}
	delete pdlg;
}

//void FalconCalcQt::on_actionSystemMode_triggered()
//{
//	_actScheme = Scheme::schSystem;
//	_schemeVector->PrepStyle(_actScheme);
//	ui.actionSystemMode->setChecked(true);
//}
void FalconCalcQt::on_actionLightMode_triggered()
{
	_actScheme = Scheme::schLight;
	_schemeVector->PrepStyle(_actScheme);
	ui.actionLightMode->setChecked(true);
	//__SaveStyle("light");
}
void FalconCalcQt::on_actionDarkMode_triggered()
{
	_actScheme = Scheme::schDark;
	_schemeVector->PrepStyle(_actScheme);
	ui.actionDarkMode->setChecked(true);
	//__SaveStyle("dark");
}
void FalconCalcQt::on_actionBlackMode_triggered()
{
	_actScheme = Scheme::schBlack;
	_schemeVector->PrepStyle(_actScheme);
	ui.actionBlackMode->setChecked(true);
	//__SaveStyle("black");
}
void FalconCalcQt::on_actionBlueMode_triggered()
{
	_actScheme = Scheme::schBlue;
	_schemeVector->PrepStyle(_actScheme);
	ui.actionBlueMode->setChecked(true);
	//__SaveStyle("blue");
}

void FalconCalcQt::on_cbInfix_currentTextChanged(const QString& newText)
{
	if (_busy)
		return;
	++_busy;
	if(newText.isEmpty())
	{
		ui.cbInfix->setCurrentIndex(-1);
		ui.cbInfix->setFocus();
		_ShowMessageOnAllPanels("");
		_SetResultLabelText(EEC_NO_ERROR);
		--_busy;
		return;
	}
	try 
	{
		lengine->infix = newText;
		RealNumber res = lengine->Calculate();
		EngineErrorCodes eec;
		if (res.Errors())
			eec = EEC_DOMAIN_ERROR;
		else
			eec = EEC_NO_ERROR;
		
		_SetResultLabelText(eec);
		_added = false;
	}
	catch (EngineErrorCodes eec)
	{
		_SetResultLabelText(eec);
	}
	_ShowResults();
	--_busy;
}

void FalconCalcQt::on_actionSelectFont_triggered()
{
    on_btnStringFont_clicked();
}
void FalconCalcQt::on_actionHelp_triggered()
{
	if (!HelpDialog::helpVisible)
	{
		HelpDialog* ph = new HelpDialog(this);
		ph->setAttribute(Qt::WA_DeleteOnClose);
		ph->show();
	}
}
void FalconCalcQt::on_actionAbout_triggered()
{
	ModernDialogParams params;
	params.hasTitleBar = false;
	//params.text = tr("About FalconCalc");
	AboutDialog* pAbD = new AboutDialog(params, _version, this);
	pAbD->setAttribute(Qt::WA_DeleteOnClose);
	pAbD->setWindowModality(Qt::ApplicationModal);
	pAbD->show();
}
void FalconCalcQt::on_btnBinary_clicked()
{
	_clipBoard->setText(ui.lblBin->text());
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_btnDecimal_clicked()	   // decimal display chaged
{
	QString text = ui.lblDec->text();
	int pos = text.indexOf(QChar(183));		   // '·'
	if (pos > 0)							   // sci or eng with display mode "normal"
	{
		text.replace(pos, 8, "E"); // replace "·10<sup>" with E
		pos = text.indexOf('<', pos);
		text.remove(pos, 6); // "</sup>"
	}
	else if ((pos = text.indexOf('x')) > 0)			// sci or eng with display mode Html
	{
		text.replace(pos, 14, "E"); // replace "·10<sup>" with E
		pos = text.indexOf('&', pos);
		text.remove(pos, 12); // "</sup>"
	}
	_clipBoard->setText(text);
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_btnHexaDecimal_clicked()
{
	_clipBoard->setText(ui.lblHex->text());
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_btnOctal_clicked()
{
	_clipBoard->setText(ui.lblOct->text());
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_btnOpenCloseDecOptions_clicked()
{
    QRect r = geometry();
    QString text = ui.btnOpenCloseDecOptions->text();

    if (ui.frmDecimal->isVisible())	  // then hide it
    {
        text[0] = QChar(0x25ba);
        ui.btnOpenCloseDecOptions->setText(text);
        ui.frmDecimal->hide();      
        int h = r.height() - hDecOptionsHeight;
        r.setHeight(h);
        setMinimumSize(QSize(r.width(), h));
        setMaximumSize(QSize(r.width(), h));
		_decOpen = false;
    }
    else							// not visible:show it
    {
        text[0] = QChar(0x25bc);
        ui.btnOpenCloseDecOptions->setText(text);
        int h = r.height() + hDecOptionsHeight;
        r.setHeight(h);
        setMinimumSize(QSize(r.width(), h));
        setMaximumSize(QSize(r.width(), h));
        ui.frmDecimal->show();
		_decOpen = true;
    }
	if (_pHist && _histDialogSnapped)
		_PlaceWidget(*_pHist, Placement::pmBottom);
	if (_pVF && _varfuncDialogSnapped)
		_PlaceWidget(*_pVF, Placement::pmRight);
}

void FalconCalcQt::on_btnOpenCloseHexOptions_clicked()
{
    QRect r = geometry();
    QString text = ui.btnOpenCloseHexOptions->text();

    if (ui.gbHexOptions->isVisible())	// then close it
    {
        text[0] = QChar(0x25ba);
        int h = r.height() - hHexOptionsHeight;
        ui.btnOpenCloseHexOptions->setText(text);
        ui.gbHexOptions->hide();      
        r.setHeight(h);
        setMinimumSize(QSize(r.width(), h));
        setGeometry(r);
		_hexOpen = false;
    }
    else
    {
        text[0] = QChar(0x25bc);
        ui.btnOpenCloseHexOptions->setText(text);
        int h = r.height() + hHexOptionsHeight;
        r.setHeight(h);
        setMinimumSize(QSize(r.width(), h));
        setGeometry(r);
        ui.gbHexOptions->show();
		_hexOpen = true;
    }
	if (_pHist && _histDialogSnapped)
		_PlaceWidget(*_pHist, Placement::pmBottom);
	if (_pVF && _varfuncDialogSnapped)
		_PlaceWidget(*_pVF, Placement::pmRight);
}

void FalconCalcQt::on_btnStringFont_clicked()
{
	ModernDialogParams params;
	params.text = tr("Select Font");
	ModernFontDialog* pmfDlg = new ModernFontDialog(ui.lblChars->font(),params, this);
	if(pmfDlg->exec() == QDialog::Accepted)
		ui.lblChars->setFont(pmfDlg->selectedFont());
	delete pmfDlg;
}

void FalconCalcQt::on_btnClearInfix_clicked()
{
	ui.cbInfix->setCurrentIndex(-1);
	ui.lblResults->setText("");
	ui.cbInfix->setFocus();
}

void FalconCalcQt::on_cbThousandSep_currentIndexChanged(int newIndex)
{
	if (ui.chkThousandSep->isChecked())
	{
		lengine->displayFormat.strThousandSeparator = SmartString(newIndex > 0 ? ui.cbThousandSep->currentText()[0].unicode() : ' ');
		if (lengine->displayFormat.strThousandSeparator == SmartString('s'))	// 'space'
			lengine->displayFormat.strThousandSeparator = " ";
		_ShowResults();
	}
}

void FalconCalcQt::on_chkDecDelim_toggled(bool b)
{
	lengine->displayFormat.useFractionSeparator = ui.chkDecDelim->isChecked();
	_ShowResults();
}
void FalconCalcQt::on_chkDecDigits_toggled(bool b)
{
	lengine->displayFormat.decDigits = b ? ui.spnDecDigits->value() : -1;
	_ShowResults();
}
void FalconCalcQt::on_chkEng_toggled(bool b)
{
	if (!b && ui.chkSci->isChecked())
		return;
	if(b && ui.chkEng->isChecked())
		ui.chkSci->setChecked(!b);
	lengine->displayFormat.mainFormat = b ? NumberFormat::rnfEng : NumberFormat::rnfGeneral;
	_ShowResults();
}
void FalconCalcQt::on_chkSci_toggled(bool b)
{
	if (!b && ui.chkEng->isChecked())
		return;
	if(b && ui.chkSci->isChecked())
		ui.chkEng->setChecked(!b);
	lengine->displayFormat.mainFormat = b ? NumberFormat::rnfSci : NumberFormat::rnfGeneral;
	_ShowResults();

}
void FalconCalcQt::on_chkThousandSep_toggled(bool b)
{
	if (b)
		on_cbThousandSep_currentIndexChanged(ui.cbThousandSep->currentIndex());
	else
	{
		lengine->displayFormat.strThousandSeparator.clear();
		_ShowResults();
	}
}

union __HexFlags {
	struct {
		bool hasMinus : 1,
			hasPrefix : 1,
			asBytes : 1,
			asWords : 1,
			asDWords : 1,
			asIEEES : 1,
			asIEEED : 1,
			littleEndian : 1;
	};
	int val;
} __hexFlags;

void FalconCalcQt::_LoadHistory()
{
	QFile f(FCSettings::homePath + FalconCalcQt_HIST_FILE);
	if (f.open(QIODevice::ReadOnly))
	{
        QTextStream ifs(&f);
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
		ifs.setCodec("UTF-8");
#endif
		QString s;
		while (!ifs.atEnd())
		{
			try 
			{
				s = ifs.readLine();
			}
			catch (...)
			{
				;
			}
			_slHistory.push_back(s);
			ui.cbInfix->addItem(s);
		}
	}
}

void FalconCalcQt::_SaveHistory()
{
	QFile f(FCSettings::homePath + FalconCalcQt_HIST_FILE);
	if (f.open(QIODevice::WriteOnly))
	{
		QTextStream ofs(&f);
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
		ofs.setCodec("UTF-8");
#endif
		for (auto& s : _slHistory)
			ofs << s << "\n";
	}
}

void FalconCalcQt::_PlaceWidget(QWidget& w, Placement pm)
{
	int xw = 0,		// w's screen coordinate, place w's top left here
		yw = 0;		// no border and title bar for a ModernDialog widget
	QScreen *actScreen = screen();		// actual screen for this window (the main window)
	QRect geom = geometry();			// of main window
	QSize s = w.sizeHint();				// approx. geometry after show()
	Placement pm0 = pm;					// originally tried to place it here

	auto geomByPlacement = [&]()
		{
			switch (pm)
			{
				case Placement::pmTop:
					xw = geom.x(); yw = geom.y() - s.height();
					break;
				case Placement::pmRight:
					xw = geom.right(); yw = geom.y();
					break;
				case Placement::pmBottom:
					xw = geom.x(); yw = geom.bottom();
					break;
				default:
				case Placement::pmLeft:
					xw = geom.x() - s.width(); yw = geom.y();
					break;
			}
		};

	for(int i =0; i < 2; ++i)
	{
		geomByPlacement();

		switch (pm)
		{
			case Placement::pmTop:
				if (yw < 0)
					pm = Placement::pmBottom;
				break;
			case Placement::pmRight:
				if (xw + s.width() > actScreen->geometry().width())
					pm = Placement::pmLeft;
				break;
			case Placement::pmBottom:
				if (yw + s.height() > actScreen->geometry().bottom())
					pm = Placement::pmTop;
				break;
			default:
			case Placement::pmLeft:
				if (xw < 0)
					pm = Placement::pmRight;
				break;
		}
		if (pm == pm0)	// either OK or tried the other possibility, but that is also wrong
			break;
	}
	w.move(xw, yw);
	// DEBUG
	qDebug() << "main window: " << geom;
	qDebug() << "window initial geom. and size hint:" << w.geometry() << ", " << s;
}

void FalconCalcQt::_SetResultLabelText(EngineErrorCodes eec)
{
	ui.lblResults->setText(EngineErrorString(eec) );
	QString clr;
	if (eec != EEC_NO_ERROR)
		clr = "color:red";
	ui.lblResults->setStyleSheet(clr);
}

void FalconCalcQt::_SetHexDisplFomatForFlags()
{
	// defaults:
	lengine->displayFormat.hexFormat = HexFormat::rnHexNormal;
	lengine->displayFormat.trippleE = IEEEFormat::rntHexNotIEEE;
	lengine->displayFormat.littleEndian = false;
	lengine->displayFormat.bSignedBinOrHex = false;
	lengine->displayFormat.useNumberPrefix = false;

	if (__hexFlags.val)
	{
		if(__hexFlags.asBytes)
			lengine->displayFormat.hexFormat = HexFormat::rnHexByte;
		else if(__hexFlags.asWords)
			lengine->displayFormat.hexFormat = HexFormat::rnHexWord;
		if(__hexFlags.asDWords)
			lengine->displayFormat.hexFormat = HexFormat::rnHexDWord;
		if (__hexFlags.littleEndian)
			lengine->displayFormat.littleEndian = true;
		lengine->displayFormat.trippleE = __hexFlags.asIEEES ? IEEEFormat::rntHexIEEE754Single : (__hexFlags.asIEEED ? IEEEFormat::rntHexIEEE754Double:IEEEFormat::rntHexNotIEEE);
		lengine->displayFormat.bSignedBinOrHex = __hexFlags.hasMinus;
		lengine->displayFormat.useNumberPrefix = __hexFlags.hasPrefix;
	}
	++_busy;
	ui.chkBytes->setChecked(__hexFlags.asBytes);
	ui.chkWords->setChecked(__hexFlags.asWords);
	ui.chkDWords->setChecked(__hexFlags.asDWords);
	ui.chkIEEESingle->setChecked(__hexFlags.asIEEES);
	ui.chkIEEEDouble->setChecked(__hexFlags.asIEEED);
	--_busy;
	_ShowResults();
}

void FalconCalcQt::on_chkHexPrefix_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.hasPrefix= b;
	_SetHexDisplFomatForFlags();
}

void FalconCalcQt::on_chkMinus_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.hasMinus = b;
	_SetHexDisplFomatForFlags();
}
void FalconCalcQt::on_chkBytes_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.asBytes = b;
	if(b)
		__hexFlags.asWords = __hexFlags.asDWords = false;
	_SetHexDisplFomatForFlags();
}
void FalconCalcQt::on_chkWords_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.asWords = b;
	if (b)
		__hexFlags.asBytes = __hexFlags.asDWords = false;
	_SetHexDisplFomatForFlags();
}
void FalconCalcQt::on_chkDWords_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.asDWords = b;
	if (b)
		__hexFlags.asBytes = __hexFlags.asWords = false;
	_SetHexDisplFomatForFlags();
}
void FalconCalcQt::on_chkIEEESingle_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.asIEEES = b;
	if(b)
		__hexFlags.asIEEED = false;

	_SetHexDisplFomatForFlags();
}
void FalconCalcQt::on_chkIEEEDouble_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.asIEEED = b;
	if(b)
		__hexFlags.asIEEES = false;
	_SetHexDisplFomatForFlags();

}
void FalconCalcQt::on_chkLittleEndian_toggled(bool b)
{
	if (_busy)
		return;
	__hexFlags.littleEndian = b;
	_SetHexDisplFomatForFlags();
}

void FalconCalcQt::_AngUnitCommon(int au)
{
	if (_busy)
		return;

	lengine->displayFormat.angUnit = (LongNumber::AngularUnit)au;
	lengine->Calculate();
	_ShowResults();
	ui.cbInfix->setFocus();
}

void FalconCalcQt::on_rbDeg_toggled(bool b)
{
	if (!b)
		return;
	_AngUnitCommon((int)LongNumber::AngularUnit::auDeg);
}
void FalconCalcQt::on_rbRad_toggled(bool b)
{
	if (!b)
		return;
	_AngUnitCommon((int)LongNumber::AngularUnit::auRad);
}
void FalconCalcQt::on_rbGrad_toggled(bool b)
{
	if (!b)
		return;
	_AngUnitCommon((int)LongNumber::AngularUnit::auGrad);
}
void FalconCalcQt::on_rbTurns_toggled(bool b)
{
	if (!b)
		return;
	_AngUnitCommon((int)LongNumber::AngularUnit::auTurn);
}

void FalconCalcQt::on_rbNormal_toggled(bool b)
{
	if (!b)
		return;
	lengine->displayFormat.expFormat = ExpFormat::rnsfGraph;
	_ShowResults();
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_rbHtml_toggled(bool b)
{
	if (!b)
		return;
	lengine->displayFormat.expFormat = ExpFormat::rnsfSciHTML;
	_ShowResults();
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_rbTex_toggled(bool b)
{
	if (!b)
		return;
	lengine->displayFormat.expFormat = ExpFormat::rnsfSciTeX;
	_ShowResults();
	ui.cbInfix->setFocus();
}
void FalconCalcQt::on_rbNone_toggled(bool b)
{
	if (!b)
		return;
	lengine->displayFormat.expFormat = ExpFormat::rnsfE;
	_ShowResults();
	ui.cbInfix->setFocus();
}

void FalconCalcQt::on_spnDecDigits_valueChanged(int val)
{
	lengine->displayFormat.decDigits = ui.chkDecDigits->isChecked() ? val : -1;
	if(ui.chkDecDigits->isChecked())
		_ShowResults();
}


static const QString
		LANGUAGE("language"),
		MAINFORMAT("mainFormat"),
		DECFORMAT("decFormat"),
		HEXFORMAT("hexFormat"),
		FONTNAME("fontName"),
		FONTDATA("fontData"),
		OPTIONS("options"),
		HISTOPTIONS("histOptions"),
		VARCOLS("varCols"),
		LAST("last");

/*=============================================================
 * TASK   : reads line from file splits it up first at a '=' sign, 
 *			then the remaining at '|' delimiters
 * PARAMS : ifs: open text stream
 *			data: split up line, field #0 is the key
 * EXPECTS:
 * GLOBALS:
 * RETURNS: >0  => (# of strings in line + 1) and data filled
 *			<=0  => error, equal line not found
 * REMARKS: keeps empty fields as empty wstrings
 *------------------------------------------------------------*/
static int __ReadAndSplitLine(QTextStream& ifs, QStringList& data)
{
	if (ifs.atEnd())	// no more output?
		return 0;

	static QString qs;
	do
	{
		qs = ifs.readLine();
		qs = qs.trimmed();
	} while (!ifs.atEnd() && (qs.isEmpty() || qs[0] == '#') );

	int n = qs.indexOf('='); // format: key=val1|val2|val3...
	if (n < 0)
		return -1;

	data.clear();
	data.push_back(qs.left(n));
	data += qs.mid(n+1).split('|');
	return data.size();
}

bool FalconCalcQt::_LoadState()
{
	QString name = FCSettings::homePath + FalconCalcQt_STATE_FILE;
    QFile fcfg(name);
	if (!fcfg.open(QIODevice::ReadOnly))
		return false;
	
    QTextStream ifcfg(&fcfg);
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    ifcfg.setCodec("UTF-8");
#endif
    QString s;
    s = ifcfg.readLine();
    if (! s.startsWith(STATE_VER_STRING) )
		return false;
	int l = s.length(), j = STATE_VER_STRING.length();
	if (l == 0 || j < l)
	{
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
        _version = _GetVersion(s.mid(j-1,l-j));
#else
		_version = _GetVersion(QStringRef(&s, j - 1, l - j));
#endif
		if (_version > VERSION_INT)
			QMessageBox::warning(this, tr("FalconCalcQt - Error"), tr("%1 is for a newer version of the program.\nThere might be problems with it.").arg(FalconCalcQt_DAT_FILE));
	}

	QStringList data;
	int n, val = 0;

	auto language = [&]()-> bool
		{
			if (n == 2 && data[0] == LANGUAGE)	// only one field
			{
				_appLanguage = data[1] == "hu" ? AppLanguage::lanHun : data[1] == "en" ? AppLanguage::lanEng : AppLanguage::lanNotSet;
				return true;
			}
			return false;
		};
	auto mainFormat = [&]()	-> bool // returns true if not processed, false if processed
		{
			if (n == 2 && data[0] == MAINFORMAT)	// only one field
			{
				val = data[1].toInt();
				lengine->displayFormat.mainFormat = static_cast<NumberFormat>(val);
				++_busy;
				switch (lengine->displayFormat.mainFormat)
				{
					case NumberFormat::rnfSci:
						ui.chkSci->setChecked(true);
						break;
					case NumberFormat::rnfEng:
						ui.chkEng->setChecked(true);
						break;
					default:
						break;
				}
				--_busy;
				return true;
			}
			return false;
		};
	auto decFormat = [&]()
		{
			if (n == 6 && data[0] == DECFORMAT)		// 6 fields
			{
				++_busy;
				// 1: decimal digits
				val = data[1].toInt();	// # of decimal digits n > 0 => used digits, n < 0 => used = abs(n+1)
				lengine->displayFormat.decDigits = val;
				if (val >= 0)
					ui.chkDecDigits->setChecked(true);
				else
					val = std::abs(val + 1);
				ui.spnDecDigits->setValue(val);
				// 2: exponent display format
				val = data[2].toInt();	// (0)E: 1E5, (1)HTML: 1<sp>12</sup>, (2)TeX: 1^{12}, (3)normal: 1²³
				lengine->displayFormat.expFormat = static_cast<ExpFormat>(val);

				// ExpFormat::rnsfUTF8 is only used for the variables table
				if (lengine->displayFormat.expFormat == ExpFormat::rnsfE)
					ui.rbNone->setChecked(true);
				else if (lengine->displayFormat.expFormat == ExpFormat::rnsfSciHTML)
					ui.rbHtml->setChecked(true);
				else if (lengine->displayFormat.expFormat == ExpFormat::rnsfSciTeX)
					ui.rbTex->setChecked(true);
				else if (lengine->displayFormat.expFormat == ExpFormat::rnsfGraph)
				{
					ui.rbNormal->setChecked(true);
				}
				// 3: thousand separator string
				if (!data[3].isEmpty())	// can only be '.', ',' and space
				{
					if (data[3][0] == '1')
						ui.chkThousandSep->setChecked(true);
					else if (data[3][1] == '0')
						ui.cbThousandSep->setCurrentIndex(0);
					else if (data[3][1] == '1')
						ui.cbThousandSep->setCurrentIndex(1);
					else if (data[3][1] == '2')
						ui.cbThousandSep->setCurrentIndex(2);
					if (ui.chkThousandSep->isChecked())
						lengine->displayFormat.strThousandSeparator = SmartString(ui.cbThousandSep->currentIndex() > 0 ? ui.cbThousandSep->currentText()[0].unicode() : ' ');
				}
				// 4: fraction separator
				if (!data[4].isEmpty() && data[4] == "1")
					ui.chkDecDelim->setChecked(true);
				// 5: angular unit 0:
				if (!data[5].isEmpty())
				{
					lengine->displayFormat.angUnit = static_cast<AngularUnit>(data[5].toInt());
					switch (lengine->displayFormat.angUnit)
					{
						default:
						case AngularUnit::auDeg:  ui.rbDeg->setChecked(true); break;
						case AngularUnit::auRad:  ui.rbRad->setChecked(true); break;
						case AngularUnit::auTurn: ui.rbTurns->setChecked(true); break;
						case AngularUnit::auGrad: ui.rbGrad->setChecked(true); break;
					}
				}
				--_busy;

				return true;
			}
			return false;

		};
	auto hexFormat = [&]()
		{
			if (n == 6 && data[0] == HEXFORMAT)	// 5 fields
			{
				++_busy;
				// 1. main Hex format
				int val = data[1].toInt();
				lengine->displayFormat.hexFormat = static_cast<HexFormat>(val);
				switch (lengine->displayFormat.hexFormat)
				{
					case HexFormat::rnHexNormal:
						break;
					case HexFormat::rnHexByte:
						ui.chkBytes->setChecked(true);
						break;
					case HexFormat::rnHexWord:
						ui.chkWords->setChecked(true);
						break;
					case HexFormat::rnHexDWord:
						ui.chkDWords->setChecked(true);
						break;
				}
				// 2. endianness
				val = data[2].toInt();
				if (val)
					ui.chkLittleEndian->setChecked(true);
				// 3. signed bin or hex?
				val = data[3].toInt();
				if (val)
					ui.chkMinus->setChecked(true);
				// 4. IEEE format
				val = data[4].toInt();
				// val = 0: no check
				if (val == 1)
					ui.chkIEEESingle->setChecked(true);
				else if (val == 2)
					ui.chkIEEEDouble->setChecked(true);
				--_busy;
				// 5. number prefix is used on hex. numbers
				val = data[5].toInt();
				lengine->displayFormat.useNumberPrefix = val;
				ui.chkHexPrefix->setChecked(val);
				return true;
			}
			return false;

		};
	auto fontName = [&]()
		{
			if (n == 2 && data[0] == FONTNAME)  // 2 fields
			{
				QFont f = ui.lblChars->font();
				f.setFamily(data[1]);
				ui.lblChars->setFont(f);
				return true;
			}
			return false;

		};
	auto fontData = [&]()
		{
			if (n == 3 && data[0] == FONTDATA)	// 3 fields
			{
				QFont f = ui.lblChars->font();
				f.setPointSizeF(data[1].toFloat());
				f.setFamily(data[2]);
				//QPen pen = ui.lblChars->color();//  
				//pen.setColor(QColor(data[3]));
				ui.lblChars->setFont(f);
				return true;
			}
			return false;

		};
	auto options = [&]()					  // 3 fields
		{
			if ( (n == 3 || n == 4) && data[0] == OPTIONS)
			{
				if(data[1].toInt() == 0)
					_decOpen = false;		 // default: true - it was open on creation
				if(data[2].toInt() == 0)
					_hexOpen = false;
				if (n == 4)
				{
					_actScheme = (Scheme)data[3].toInt();
					if (_actScheme == Scheme::schSystem)	// no system mode because of no window caption bar
						_actScheme = Scheme::schLight;
				}
				return true;
			}
			return false;

		};
	auto histOptions = [&]()
		{
			if (n == 5 && data[0] == HISTOPTIONS)	// 5 fields
			{
				_watchTimeout = data[1].toInt();
				_maxHistDepth = data[2].toInt();
				_historySorted = data[3].toInt() != 0;
				_minCharLength = data[4].toInt();

				if (_watchTimeout > 0)
				{
					_watchdogTimer.setInterval(_watchTimeout * 1000);
					emit _StartTimer();
				}
				return true;
			}
			return false;

		};
	auto varCols = [&]()
		{
			if (n == 9 && data[0] == VARCOLS)
			{
				for (int col = 0; col < 4; ++col)
				{
					_varColWidths[0][col] = data[col + 1].toInt();
					_varColWidths[1][col] = data[col + 4 + 1].toInt();
				}
				return true;
			}
			return false;
		};
	auto last = [&](QString& lastinfix)
		{
			if (n == 2 && data[0] == LAST)
			{
				lastinfix = data[1];
			}
		};

	QString wsLlastInfix;

	while ((n = __ReadAndSplitLine(ifcfg, data)) > 0)
	{
		if (!language())
			if (!mainFormat())
				if (!decFormat())
					if (!hexFormat())
						if (!fontName())
							if (!fontData())
								if (!options())
									if (!histOptions())
										if (!varCols())
											last(wsLlastInfix);
	}

	switch (_appLanguage)
	{
		case AppLanguage::lanEng: 
//			ui.actionEnglish->setChecked(true);
			ui.actionHungarian->setChecked(false);
			break;
		case AppLanguage::lanHun: 
			ui.actionEnglish->setChecked(false);
			ui.actionHungarian->setChecked(true);
			break;

		default:
		case AppLanguage::lanNotSet: break;
	}

	switch (_actScheme)
	{
		case Scheme::schSystem:
////#ifndef _MSC_VER
//			_actScheme = Scheme::schBlack;		 // to signal to make size changes under linux
////#endif
//			on_actionSystemMode_triggered();
			break;
		case Scheme::schLight:
			on_actionLightMode_triggered();
			break;
		case Scheme::schDark:
			on_actionDarkMode_triggered();
			break;
		case Scheme::schBlack:
			on_actionBlackMode_triggered();
			break;
		case Scheme::schBlue:
			on_actionBlueMode_triggered();
			break;
	}

	_EnableMyTimer(_watchTimeout > 0);
	--_busy;
	return true;
}

bool FalconCalcQt::_SaveState()
{	
	QString name = FCSettings::homePath + FalconCalcQt_STATE_FILE;
	QFile f(name);
	if (!f.open(QIODevice::WriteOnly))
		return false;

	QTextStream ofs(&f);
#if QT_VERSION < QT_VERSION_CHECK(6,0,0)
    ofs.setCodec("UTF-8");
#endif
	ofs << STATE_VER_STRING << VERSION_STRING << "\n";
	if(_appLanguage != AppLanguage::lanNotSet)
		ofs << LANGUAGE << "=" << (_appLanguage == AppLanguage::lanHun ? "hu":"en") << "\n";
	ofs << MAINFORMAT << "=" << (int)lengine->displayFormat.mainFormat << "\n";

	//int u = UpDown1->Position() + (chkDecDigits->Checked() ? 0x100 : 0); // 0x100: checked state. must use Position as num_digits may be -1
	QString wsep = (ui.chkThousandSep->isChecked() ? "1" : "0") + QString().setNum(ui.cbThousandSep->currentIndex());
	ofs << DECFORMAT << "=" << lengine->displayFormat.decDigits << "|" << (int)lengine->displayFormat.expFormat
		<< "|" << wsep << "|" << (int)lengine->displayFormat.useFractionSeparator
		<< "|" << (int)lengine->AngleUnit() << "\n";

	ofs << HEXFORMAT << "=" << (int)lengine->displayFormat.hexFormat << "|" << (int)lengine->displayFormat.littleEndian << "|" <<
		(int)lengine->displayFormat.bSignedBinOrHex << "|" << (int)lengine->displayFormat.trippleE << "|" << (int)lengine->displayFormat.useNumberPrefix << "\n";

	ofs << FONTNAME << "=" << ui.lblChars->font().family() << "\n";
	ofs << FONTDATA << "=" << (int)ui.lblChars->font().pointSize() << "|" << (int)ui.lblChars->font().style() << "|" << _lblTextColor.name() << "\n";
	ofs << OPTIONS << "=" << _decOpen << "|" << _hexOpen << "|" << (int)_actScheme << "\n";
	ofs << HISTOPTIONS << "=" << _watchTimeout << "|" << _maxHistDepth << "|" << _historySorted << "|" << _minCharLength << "\n";
	ofs << VARCOLS << "=";
		for (int col = 0; col < 4; ++col)
		{
			ofs << _varColWidths[0][col];
			ofs << "|";
		}
		for (int col = 0; col < 4; ++col)
		{
			ofs << _varColWidths[1][col];
			if (col != 3)
				ofs << "|";
		}
	if (!ui.cbInfix->currentText().isEmpty())
		ofs << LAST << ui.cbInfix->currentText() << "\n";
	return true;
}

void FalconCalcQt::_AddToHistory(QString infix)
{
	infix = infix.trimmed(); 	
							// do not add too short strings	or invalid expressions
	if (infix.isEmpty() || _minCharLength >= infix.length() || lengine->resultType == FalconCalc::LittleEngine::ResultType::rtInvalid)
		return;

	SmartString ssinfix(infix);

	if (LittleEngine::variables.count(ssinfix) || LongNumber::constantsMap.count(ssinfix))		// single, already defined variable?
	{
		_added = true;	// so won't try it to add again
		return;
	}
	// no it's an expression, maybe a definition, we don't care
	int n,m;
	if((n = ui.cbInfix->findText(infix)) < 0)	// not already in combobox?
		ui.cbInfix->insertItem(0, infix);		// add it at the top
	if ((m = _slHistory.indexOf(infix)) < 0)	// not already in history?
		_slHistory.push_front(infix);			// new line to the top

	if (_maxHistDepth)		 // 0: unlimited
	{
		if(n < 0) while ((int)_maxHistDepth < ui.cbInfix->count())		   // if added
					ui.cbInfix->removeItem(ui.cbInfix->count() - 1);
		if(m < 0) while ((int)_maxHistDepth < _slHistory.size())		   // if added
					_slHistory.pop_back();
	}
	// history may be sorted, but the combobox is always in order of last used, so we don't sort it
	if (_historySorted)
		_slHistory.sort();
	if (n < 0 || m < 0)	// if added to either list
		_added = true;

	if (_pHist)
	{
		_pHist->Clear();
		_pHist->SetList(_slHistory);
	}
}

/*=============================================================
 * TASK   : get pixel width of a HTML formatted (Rich text) string
 *			that will be shown on a label
 * PARAMS : font - it should be drawn with this font
 *			qs   - string to display
 * EXPECTS:
 * GLOBALS:
 * RETURNS:
 * REMARKS:
 *------------------------------------------------------------*/
static int __GetPixelWidthOfRichTextString(QFont& font, const QString& qs)
{
	QTextDocument doc;
	doc.setHtml(qs);
	doc.setDefaultFont(font);
	doc.setDocumentMargin(0);   // QLabel has no margins
	doc.setTextWidth(-1);

	// DEBUG
	//QFontMetrics fmf(font);
	//qDebug("%d - %f", fmf.horizontalAdvance(qs), doc.idealWidth());
	// /DEBUG
	return (int)doc.idealWidth();
}

void FalconCalcQt::_ShowResults()
{
	if (ui.cbInfix->currentText().isEmpty() || lengine->resultType == LittleEngine::ResultType::rtInvalid)
		_ShowMessageOnAllPanels("???");
	else if(lengine->resultType == LittleEngine::ResultType::rtDefinition)
		_ShowMessageOnAllPanels("Definition");
	else
	{
		QString qs = lengine->ResultAsDecString().toQString();	
		// special handling for the decimal text string because it may contain rich text (superscripts)
		ExpFormat ef = lengine->displayFormat.expFormat;	// save format

		int posx = qs.indexOf(u'×');
		if (posx < 0)
			posx = qs.indexOf(u'·');
		
		// get pixel width of strings of base string and "exponent" (e.g. x10^{123456)) and 1.2)
		QFont qf = ui.lblDec->font();

		if (ef == ExpFormat::rnsfSciHTML)		   // want a literal string there
		{
			qs.replace("<", "&lt;");
			qs.replace(">", "&gt;");
		}
		else if (ef == ExpFormat::rnsfGraph)	   // make it HTML
		{
			qs.replace("^{", "<sup>");
			qs.replace("}", "</sup>");
		}
		int pxwNum=0, pxwExp=0, pxwLbl = ui.lblDec->width()-4;

		QString qsExp;
		if ( (pxwNum = __GetPixelWidthOfRichTextString(qf, qs)) > pxwLbl)	// too long string: cut digits from base, until it fits
		{
			if (posx > 0)				// multiplication sign 'x'  or '·'
			{
				qsExp = qs.mid(posx);	// separate exponent part from string
				qs = qs.left(posx);
			}
			if (!qsExp.isEmpty())
				pxwExp = __GetPixelWidthOfRichTextString(qf, qsExp);
			int l = qs.length();
			// discard characters from end of string until it fits into the width of the label
			// this does not round the number, so 0.9999..99 does remain 0.999...9 when the last digit is cut
			while (l-- && pxwNum + pxwExp > pxwLbl)
				pxwNum = __GetPixelWidthOfRichTextString(qf, qs.mid(0,l));	// width of remaining string

			qs.remove(l, qs.length()+1);
		}
		qs += qsExp;
		
		//lengine->displayFormat.expFormat = ef;			   // restore format

		ui.lblDec->setText(qs);
		ui.lblHex->setText(lengine->ResultAsHexString().toQString());
		ui.lblOct->setText(lengine->ResultAsOctString().toQString());
		ui.lblBin->setText(lengine->ResultAsBinString().toQString());
		ui.lblChars->setText(lengine->ResultAsCharString().toQString());
	}
	ui.cbInfix->setFocus();
}

void FalconCalcQt::_ShowMessageOnAllPanels(QString s)
{
	ui.lblDec->setText(s);
	ui.lblHex->setText(s);
	ui.lblOct->setText(s);
	ui.lblBin->setText(s);
}

void FalconCalcQt::_SlotDataFromHistory(QString qs)
{
	if (qs.isEmpty())
		return;
	ui.cbInfix->setCurrentText(qs);
	ui.cbInfix->setFocus();
}

void FalconCalcQt::_watchdogTimerSlot()
{
	if (_added)
		return;
	_AddToHistory(ui.cbInfix->currentText());
}


void FalconCalcQt::_SlotRemoveHistLine(int row)
{
	if (row >= 0)
	{
		_slHistory.removeAt(row);
		_pHist->SetList(_slHistory);
	}
}
void FalconCalcQt::_SlotClearHistory()
{
	on_actionClearHistory_triggered();
}

void FalconCalcQt::_SlotHistOptions()
{
	on_actionHistOptions_triggered();
}

void FalconCalcQt::_SlotHistMoved()
{
	if (_busy)
		return;

	_histDialogSnapped = false;
}

void FalconCalcQt::_SlotVarTabChanged(int newTab)
{
	_actTab = newTab;
}

void FalconCalcQt::_SlotVarFuncTableDoubleClicked(QString& name)
{
	activateWindow();
	QLineEdit* ple = ui.cbInfix->lineEdit();
	ui.cbInfix->lineEdit()->setFocus();
	QString qs = ple->text();
	int cp = ple->cursorPosition();
	int start = ple->selectionStart(), // no selection => start = -1
		len = ple->selectionLength();
	bool isFunc = name.endsWith('(');
	int namelen = name.length();

	if (start >= 0)		  // variables:replace selection with 'name'
	{					  // functions: add selection to name + closing bracket
		cp = start;
		if (isFunc)
		{
			name += ui.cbInfix->lineEdit()->selectedText() + ')';
			namelen = name.length();
		}
	}
	else
		start = cp;
	qs = qs.left(start) + name + qs.mid(start + len);

	ui.cbInfix->setCurrentText(qs);
	ui.cbInfix->lineEdit()->setCursorPosition(cp + namelen);
}

