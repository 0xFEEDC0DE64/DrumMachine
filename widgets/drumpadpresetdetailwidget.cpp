#include "drumpadpresetdetailwidget.h"
#include "ui_drumpadpresetdetailwidget.h"

#include "drumpadpresets.h"

DrumPadPresetDetailWidget::DrumPadPresetDetailWidget(QWidget *parent) :
    QScrollArea{parent},
    m_ui{std::make_unique<Ui::DrumPadPresetDetailWidget>()},
    m_tagsModel{this}
{
    m_ui->setupUi(this);

    m_ui->listViewTags->setModel(&m_tagsModel);
    // Keep metadata compact; additional tags remain accessible by scrolling.
    m_ui->listViewTags->setFixedHeight(4*(m_ui->listViewTags->fontMetrics().height()+4)
                                      +2*m_ui->listViewTags->frameWidth());
}

DrumPadPresetDetailWidget::~DrumPadPresetDetailWidget() = default;

void DrumPadPresetDetailWidget::setPreset(const drumpad_presets::Preset &preset)
{
    constexpr const auto applyField = [](QWidget *edit, const auto &field){
        edit->setEnabled(field.has_value());
        edit->setVisible(field.has_value());
    };
    constexpr const auto applyLineEdit = [applyField](QLineEdit *edit, const auto &field){
        applyField(edit, field);
        edit->setText(field ? *field : QString{});
    };
    constexpr const auto applySpinBox = [applyField](QSpinBox *edit, const auto &field){
        applyField(edit, field);
        edit->setValue(field ? *field : -1);
    };
    constexpr const auto applyCheckBox = [applyField](QCheckBox *edit, const auto &field){
        applyField(edit, field);
        edit->setChecked(field ? *field : false);
    };
    constexpr const auto applyDateTimeEdit = [applyField](QDateTimeEdit *edit, const auto &field){
        applyField(edit, field);
        edit->setDateTime(field ? *field : QDateTime{});
    };

    applyLineEdit(m_ui->lineEditId, preset.id);
    applyLineEdit(m_ui->lineEditName, preset.name);
    applyLineEdit(m_ui->lineEditAuthor, preset.author);
    applyLineEdit(m_ui->lineEditOrderBy, preset.orderBy);
    applyLineEdit(m_ui->lineEditVersion, preset.version);
    applySpinBox(m_ui->spinBoxTempo, preset.tempo);
    m_ui->imageIcon->setSource(QUrl(preset.icon.value_or(QString{})));
    m_ui->imageIcon->setVisible(preset.icon.has_value() && !preset.icon->isEmpty());
    m_ui->labelIcon->setVisible(!m_ui->imageIcon->isHidden());
    applySpinBox(m_ui->spinBoxPrice, preset.price);
    applySpinBox(m_ui->spinBoxPriceForSession, preset.priceForSession);
    applyCheckBox(m_ui->checkBoxHasInfo, preset.hasInfo);
    applyField(m_ui->listViewTags, preset.tags);
    applyCheckBox(m_ui->checkBoxDeleted, preset.DELETED);
    applySpinBox(m_ui->spinBoxDifficulty, preset.difficulty);
    applySpinBox(m_ui->spinBoxSample, preset.sample);
    m_ui->audioPreview1->setSource(QUrl(preset.audioPreview1URL.value_or(QString{})), preset.audioPreview1Name.value_or(QString{}));
    m_ui->audioPreview1->setVisible(preset.audioPreview1URL.has_value() && !preset.audioPreview1URL->isEmpty());
    m_ui->labelAudioPreview1->setVisible(!m_ui->audioPreview1->isHidden());
    m_ui->audioPreview2->setSource(QUrl(preset.audioPreview2URL.value_or(QString{})), preset.audioPreview2Name.value_or(QString{}));
    m_ui->audioPreview2->setVisible(preset.audioPreview2URL.has_value() && !preset.audioPreview2URL->isEmpty());
    m_ui->labelAudioPreview2->setVisible(!m_ui->audioPreview2->isHidden());
    m_ui->imageImagePreview1->setSource(QUrl(preset.imagePreview1.value_or(QString{})));
    m_ui->imageImagePreview1->setVisible(preset.imagePreview1.has_value() && !preset.imagePreview1->isEmpty());
    m_ui->labelImagePreview1->setVisible(!m_ui->imageImagePreview1->isHidden());
    applyLineEdit(m_ui->lineEditVideoPreview, preset.videoPreview);
    applyLineEdit(m_ui->lineEditVideoTutorial, preset.videoTutorial);
    // TODO files
    // TODO beatschool
    // TODO easyPlay
    applyDateTimeEdit(m_ui->dateTimeEditTimestamp, preset.timestamp);

    m_tagsModel.setPreset(preset);
}

void DrumPadPresetDetailWidget::injectNetworkAccessManager(QNetworkAccessManager &manager)
{
    m_ui->audioPreview1->injectNetworkAccessManager(manager);
    m_ui->audioPreview2->injectNetworkAccessManager(manager);
    m_ui->imageIcon->injectNetworkAccessManager(manager);
    m_ui->imageImagePreview1->injectNetworkAccessManager(manager);
}
