#include "OBSAbout.hpp"

#include <widgets/OBSBasic.hpp>
#include <utility/RemoteTextThread.hpp>

#include <qt-wrappers.hpp>
#include <bw/bw-marca.hpp>


#include <json11.hpp>

#include "moc_OBSAbout.cpp"

using namespace json11;

extern bool steam;

OBSAbout::OBSAbout(QWidget *parent) : QDialog(parent), ui(new Ui::OBSAbout)
{
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

	ui->setupUi(this);

	/* BW 25/12/2026: nome próprio; sem pedidos de doação nem páginas do OBS */
	ui->name->setText(QT_UTF8(BW_NOME));

	QString bitness;

	if (sizeof(void *) == 4) {
		bitness = " (32 bit)";
	} else if (sizeof(void *) == 8) {
		bitness = " (64 bit)";
	}

	QString ver = obs_get_version_string();

	/* BW 25/12/2026: versão desta edição; a base e o commit ficam no texto de crédito */
	ui->version->setText(QT_UTF8(BW_VERSAO) + bitness);

	ui->contribute->setText(QTStr("About.Contribute"));

	if (steam) {
		delete ui->donate;
	} else {
		ui->donate->setText("&nbsp;&nbsp;<a href='https://obsproject.com/contribute'>" + QTStr("About.Donate") +
				    "</a>");
		ui->donate->setTextInteractionFlags(Qt::TextBrowserInteraction);
		ui->donate->setOpenExternalLinks(true);
	}

	ui->getInvolved->setText("&nbsp;&nbsp;<a href='https://obsproject.com/developer-contributing'>" +
				 QTStr("About.GetInvolved") + "</a>");
	ui->getInvolved->setTextInteractionFlags(Qt::TextBrowserInteraction);
	ui->getInvolved->setOpenExternalLinks(true);

	ui->contribute->hide();
	if (!steam) {
		ui->donate->hide();
	}
	ui->getInvolved->hide();

	ui->about->setText("<a href='#'>" + QTStr("About") + "</a>");
	ui->authors->setText("<a href='#'>" + QTStr("About.Authors") + "</a>");
	ui->license->setText("<a href='#'>" + QTStr("About.License") + "</a>");

	ui->name->setProperty("class", "text-heading");
	ui->version->setProperty("class", "text-large");
	ui->about->setProperty("class", "bg-base");
	ui->authors->setProperty("class", "bg-base");
	ui->license->setProperty("class", "bg-base");
	ui->info->setProperty("class", "");

	connect(ui->about, &ClickableLabel::clicked, this, &OBSAbout::ShowAbout);
	connect(ui->authors, &ClickableLabel::clicked, this, &OBSAbout::ShowAuthors);
	connect(ui->license, &ClickableLabel::clicked, this, &OBSAbout::ShowLicense);

	QPointer<OBSAbout> about(this);

	/* BW 25/12/2026: a lista de apoiadores do OBS era buscada na internet; aqui fica o
	 * crédito ao OBS Studio e o aviso de versão modificada, sem acesso à rede. */
	ui->textBrowser->setOpenExternalLinks(true);
	ShowAbout();
}

void OBSAbout::ShowAbout()
{
	OBSBasic *main = OBSBasic::Get();

	/* BW 25/12/2026: crédito e aviso de versão modificada (textos em BW.Sobre.*) */
	const QString bwBase = QString("%1.%2.%3")
					.arg(LIBOBS_API_MAJOR_VER)
					.arg(LIBOBS_API_MINOR_VER)
					.arg(LIBOBS_API_PATCH_VER);
	/* BW 27/12/2026: crédito dos módulos de código aberto trazidos para dentro (nome, versão, autor e licença) */
	const QString bwModulos = QString::fromUtf8(
		"<p><b>Módulos de código aberto dentro deste programa</b><br>"
		"Move Transition 3.2.2, de Exeldro. Licença GPL v2. Usado no botão MOVER, com mudanças nossas "
		"(só a transição de mover foi mantida). Código em plugins/move-transition.</p>"
		"<p><b>Mudanças nossas no núcleo do OBS (libobs)</b><br>"
		"Ganho por mistura de som, para o volume e o Mudo do MASTER (libobs/obs-audio.c, obs.c, obs.h). "
		"Com o volume em 0 dB a mistura sai igual à do OBS original.</p>");
	ui->textBrowser->setHtml(
		QTStr("BW.Sobre.Texto").arg(bwBase, QT_UTF8(BW_URL_CODIGO), QT_UTF8(obs_get_version_string())) + bwModulos);

	if (main->patronJson.empty()) {
		return;
	}

	std::string error;
	Json json = Json::parse(main->patronJson, error);
	const Json::array &patrons = json.array_items();
	QString text;

	text += "<h1>Top Patreon contributors:</h1>";
	text += "<p style=\"font-size:16px;\">";
	bool first = true;
	bool top = true;

	for (const Json &patron : patrons) {
		std::string name = patron["name"].string_value();
		std::string link = patron["link"].string_value();
		int amount = patron["amount"].int_value();

		if (top && amount < 5000) {
			text += "</p>";
			top = false;
		} else if (!first) {
			text += "<br/>";
		}

		if (!link.empty()) {
			text += "<a href=\"";
			text += QT_UTF8(link.c_str()).toHtmlEscaped();
			text += "\">";
		}
		text += QT_UTF8(name.c_str()).toHtmlEscaped();
		if (!link.empty()) {
			text += "</a>";
		}

		if (first) {
			first = false;
		}
	}

	ui->textBrowser->setHtml(text);
}

void OBSAbout::ShowAuthors()
{
	std::string path;
	QString error = QTStr("About.Error").arg("https://github.com/obsproject/obs-studio/blob/master/AUTHORS");

#ifdef __APPLE__
	if (!GetDataFilePath("AUTHORS", path)) {
#else
	if (!GetDataFilePath("authors/AUTHORS", path)) {
#endif
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QString::fromStdString(path));

	BPtr<char> text = os_quick_read_utf8_file(path.c_str());

	if (!text || !*text) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QT_UTF8(text));
}

void OBSAbout::ShowLicense()
{
	std::string path;
	QString error = QTStr("About.Error").arg("https://github.com/obsproject/obs-studio/blob/master/COPYING");

	if (!GetDataFilePath("license/gplv2.txt", path)) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	BPtr<char> text = os_quick_read_utf8_file(path.c_str());

	if (!text || !*text) {
		ui->textBrowser->setPlainText(error);
		return;
	}

	ui->textBrowser->setPlainText(QT_UTF8(text));
}
