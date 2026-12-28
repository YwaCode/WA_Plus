#include "Ywa_ProfileDialog.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QVBoxLayout>

#include "ElaCalendarPicker.h"
#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "Ywa_AvatarCropDialog.h"
#include "Ywa_AvatarPicker.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_UserManager.h"

namespace
{
constexpr int kDialogWidth = 470;
constexpr int kDialogHeight = 600;
constexpr int kControlHeight = 34;
constexpr int kLabelWidth = 56;
constexpr int kLabelPixelSize = 13;
constexpr int kCounterWidth = 44;
constexpr int kMessageDisplayMsec = 2600;
// 与 Ywa_UserManager 校验保持一致的字数上限
constexpr int kNicknameMaxLength = 36;
constexpr int kSignatureMaxLength = 80;

// 省份 → 主要城市（地区）数据
const QList<QPair<QString, QStringList>>& provinceData()
{
    static const QList<QPair<QString, QStringList>> data = {
        {QStringLiteral("北京市"), {QStringLiteral("北京市")}},
        {QStringLiteral("天津市"), {QStringLiteral("天津市")}},
        {QStringLiteral("上海市"), {QStringLiteral("上海市")}},
        {QStringLiteral("重庆市"), {QStringLiteral("重庆市")}},
        {QStringLiteral("河北省"), {QStringLiteral("石家庄市"), QStringLiteral("唐山市"), QStringLiteral("秦皇岛市"), QStringLiteral("邯郸市"), QStringLiteral("邢台市"), QStringLiteral("保定市"), QStringLiteral("张家口市"), QStringLiteral("承德市"), QStringLiteral("沧州市"), QStringLiteral("廊坊市"), QStringLiteral("衡水市")}},
        {QStringLiteral("山西省"), {QStringLiteral("太原市"), QStringLiteral("大同市"), QStringLiteral("阳泉市"), QStringLiteral("长治市"), QStringLiteral("晋城市"), QStringLiteral("朔州市"), QStringLiteral("晋中市"), QStringLiteral("运城市"), QStringLiteral("忻州市"), QStringLiteral("临汾市"), QStringLiteral("吕梁市")}},
        {QStringLiteral("内蒙古自治区"), {QStringLiteral("呼和浩特市"), QStringLiteral("包头市"), QStringLiteral("乌海市"), QStringLiteral("赤峰市"), QStringLiteral("通辽市"), QStringLiteral("鄂尔多斯市"), QStringLiteral("呼伦贝尔市"), QStringLiteral("巴彦淖尔市"), QStringLiteral("乌兰察布市"), QStringLiteral("兴安盟"), QStringLiteral("锡林郭勒盟"), QStringLiteral("阿拉善盟")}},
        {QStringLiteral("辽宁省"), {QStringLiteral("沈阳市"), QStringLiteral("大连市"), QStringLiteral("鞍山市"), QStringLiteral("抚顺市"), QStringLiteral("本溪市"), QStringLiteral("丹东市"), QStringLiteral("锦州市"), QStringLiteral("营口市"), QStringLiteral("阜新市"), QStringLiteral("辽阳市"), QStringLiteral("盘锦市"), QStringLiteral("铁岭市"), QStringLiteral("朝阳市"), QStringLiteral("葫芦岛市")}},
        {QStringLiteral("吉林省"), {QStringLiteral("长春市"), QStringLiteral("吉林市"), QStringLiteral("四平市"), QStringLiteral("辽源市"), QStringLiteral("通化市"), QStringLiteral("白山市"), QStringLiteral("松原市"), QStringLiteral("白城市"), QStringLiteral("延边州")}},
        {QStringLiteral("黑龙江省"), {QStringLiteral("哈尔滨市"), QStringLiteral("齐齐哈尔市"), QStringLiteral("鸡西市"), QStringLiteral("鹤岗市"), QStringLiteral("双鸭山市"), QStringLiteral("大庆市"), QStringLiteral("伊春市"), QStringLiteral("佳木斯市"), QStringLiteral("七台河市"), QStringLiteral("牡丹江市"), QStringLiteral("黑河市"), QStringLiteral("绥化市"), QStringLiteral("大兴安岭地区")}},
        {QStringLiteral("江苏省"), {QStringLiteral("南京市"), QStringLiteral("无锡市"), QStringLiteral("徐州市"), QStringLiteral("常州市"), QStringLiteral("苏州市"), QStringLiteral("南通市"), QStringLiteral("连云港市"), QStringLiteral("淮安市"), QStringLiteral("盐城市"), QStringLiteral("扬州市"), QStringLiteral("镇江市"), QStringLiteral("泰州市"), QStringLiteral("宿迁市")}},
        {QStringLiteral("浙江省"), {QStringLiteral("杭州市"), QStringLiteral("宁波市"), QStringLiteral("温州市"), QStringLiteral("嘉兴市"), QStringLiteral("湖州市"), QStringLiteral("绍兴市"), QStringLiteral("金华市"), QStringLiteral("衢州市"), QStringLiteral("舟山市"), QStringLiteral("台州市"), QStringLiteral("丽水市")}},
        {QStringLiteral("安徽省"), {QStringLiteral("合肥市"), QStringLiteral("芜湖市"), QStringLiteral("蚌埠市"), QStringLiteral("淮南市"), QStringLiteral("马鞍山市"), QStringLiteral("淮北市"), QStringLiteral("铜陵市"), QStringLiteral("安庆市"), QStringLiteral("黄山市"), QStringLiteral("滁州市"), QStringLiteral("阜阳市"), QStringLiteral("宿州市"), QStringLiteral("六安市"), QStringLiteral("亳州市"), QStringLiteral("池州市"), QStringLiteral("宣城市")}},
        {QStringLiteral("福建省"), {QStringLiteral("福州市"), QStringLiteral("厦门市"), QStringLiteral("莆田市"), QStringLiteral("三明市"), QStringLiteral("泉州市"), QStringLiteral("漳州市"), QStringLiteral("南平市"), QStringLiteral("龙岩市"), QStringLiteral("宁德市")}},
        {QStringLiteral("江西省"), {QStringLiteral("南昌市"), QStringLiteral("景德镇市"), QStringLiteral("萍乡市"), QStringLiteral("九江市"), QStringLiteral("新余市"), QStringLiteral("鹰潭市"), QStringLiteral("赣州市"), QStringLiteral("吉安市"), QStringLiteral("宜春市"), QStringLiteral("抚州市"), QStringLiteral("上饶市")}},
        {QStringLiteral("山东省"), {QStringLiteral("济南市"), QStringLiteral("青岛市"), QStringLiteral("淄博市"), QStringLiteral("枣庄市"), QStringLiteral("东营市"), QStringLiteral("烟台市"), QStringLiteral("潍坊市"), QStringLiteral("济宁市"), QStringLiteral("泰安市"), QStringLiteral("威海市"), QStringLiteral("日照市"), QStringLiteral("临沂市"), QStringLiteral("德州市"), QStringLiteral("聊城市"), QStringLiteral("滨州市"), QStringLiteral("菏泽市")}},
        {QStringLiteral("河南省"), {QStringLiteral("郑州市"), QStringLiteral("开封市"), QStringLiteral("洛阳市"), QStringLiteral("平顶山市"), QStringLiteral("安阳市"), QStringLiteral("鹤壁市"), QStringLiteral("新乡市"), QStringLiteral("焦作市"), QStringLiteral("濮阳市"), QStringLiteral("许昌市"), QStringLiteral("漯河市"), QStringLiteral("三门峡市"), QStringLiteral("南阳市"), QStringLiteral("商丘市"), QStringLiteral("信阳市"), QStringLiteral("周口市"), QStringLiteral("驻马店市"), QStringLiteral("济源市")}},
        {QStringLiteral("湖北省"), {QStringLiteral("武汉市"), QStringLiteral("黄石市"), QStringLiteral("十堰市"), QStringLiteral("宜昌市"), QStringLiteral("襄阳市"), QStringLiteral("鄂州市"), QStringLiteral("荆门市"), QStringLiteral("孝感市"), QStringLiteral("荆州市"), QStringLiteral("黄冈市"), QStringLiteral("咸宁市"), QStringLiteral("随州市"), QStringLiteral("恩施州"), QStringLiteral("仙桃市"), QStringLiteral("潜江市"), QStringLiteral("天门市"), QStringLiteral("神农架林区")}},
        {QStringLiteral("湖南省"), {QStringLiteral("长沙市"), QStringLiteral("株洲市"), QStringLiteral("湘潭市"), QStringLiteral("衡阳市"), QStringLiteral("邵阳市"), QStringLiteral("岳阳市"), QStringLiteral("常德市"), QStringLiteral("张家界市"), QStringLiteral("益阳市"), QStringLiteral("郴州市"), QStringLiteral("永州市"), QStringLiteral("怀化市"), QStringLiteral("娄底市"), QStringLiteral("湘西州")}},
        {QStringLiteral("广东省"), {QStringLiteral("广州市"), QStringLiteral("韶关市"), QStringLiteral("深圳市"), QStringLiteral("珠海市"), QStringLiteral("汕头市"), QStringLiteral("佛山市"), QStringLiteral("江门市"), QStringLiteral("湛江市"), QStringLiteral("茂名市"), QStringLiteral("肇庆市"), QStringLiteral("惠州市"), QStringLiteral("梅州市"), QStringLiteral("汕尾市"), QStringLiteral("河源市"), QStringLiteral("阳江市"), QStringLiteral("清远市"), QStringLiteral("东莞市"), QStringLiteral("中山市"), QStringLiteral("潮州市"), QStringLiteral("揭阳市"), QStringLiteral("云浮市")}},
        {QStringLiteral("广西壮族自治区"), {QStringLiteral("南宁市"), QStringLiteral("柳州市"), QStringLiteral("桂林市"), QStringLiteral("梧州市"), QStringLiteral("北海市"), QStringLiteral("防城港市"), QStringLiteral("钦州市"), QStringLiteral("贵港市"), QStringLiteral("玉林市"), QStringLiteral("百色市"), QStringLiteral("贺州市"), QStringLiteral("河池市"), QStringLiteral("来宾市"), QStringLiteral("崇左市")}},
        {QStringLiteral("海南省"), {QStringLiteral("海口市"), QStringLiteral("三亚市"), QStringLiteral("三沙市"), QStringLiteral("儋州市")}},
        {QStringLiteral("四川省"), {QStringLiteral("成都市"), QStringLiteral("自贡市"), QStringLiteral("攀枝花市"), QStringLiteral("泸州市"), QStringLiteral("德阳市"), QStringLiteral("绵阳市"), QStringLiteral("广元市"), QStringLiteral("遂宁市"), QStringLiteral("内江市"), QStringLiteral("乐山市"), QStringLiteral("南充市"), QStringLiteral("眉山市"), QStringLiteral("宜宾市"), QStringLiteral("广安市"), QStringLiteral("达州市"), QStringLiteral("雅安市"), QStringLiteral("巴中市"), QStringLiteral("资阳市"), QStringLiteral("阿坝州"), QStringLiteral("甘孜州"), QStringLiteral("凉山州")}},
        {QStringLiteral("贵州省"), {QStringLiteral("贵阳市"), QStringLiteral("六盘水市"), QStringLiteral("遵义市"), QStringLiteral("安顺市"), QStringLiteral("毕节市"), QStringLiteral("铜仁市"), QStringLiteral("黔西南州"), QStringLiteral("黔东南州"), QStringLiteral("黔南州")}},
        {QStringLiteral("云南省"), {QStringLiteral("昆明市"), QStringLiteral("曲靖市"), QStringLiteral("玉溪市"), QStringLiteral("保山市"), QStringLiteral("昭通市"), QStringLiteral("丽江市"), QStringLiteral("普洱市"), QStringLiteral("临沧市"), QStringLiteral("楚雄州"), QStringLiteral("红河州"), QStringLiteral("文山州"), QStringLiteral("西双版纳州"), QStringLiteral("大理州"), QStringLiteral("德宏州"), QStringLiteral("怒江州"), QStringLiteral("迪庆州")}},
        {QStringLiteral("西藏自治区"), {QStringLiteral("拉萨市"), QStringLiteral("日喀则市"), QStringLiteral("昌都市"), QStringLiteral("林芝市"), QStringLiteral("山南市"), QStringLiteral("那曲市"), QStringLiteral("阿里地区")}},
        {QStringLiteral("陕西省"), {QStringLiteral("西安市"), QStringLiteral("铜川市"), QStringLiteral("宝鸡市"), QStringLiteral("咸阳市"), QStringLiteral("渭南市"), QStringLiteral("延安市"), QStringLiteral("汉中市"), QStringLiteral("榆林市"), QStringLiteral("安康市"), QStringLiteral("商洛市")}},
        {QStringLiteral("甘肃省"), {QStringLiteral("兰州市"), QStringLiteral("嘉峪关市"), QStringLiteral("金昌市"), QStringLiteral("白银市"), QStringLiteral("天水市"), QStringLiteral("武威市"), QStringLiteral("张掖市"), QStringLiteral("平凉市"), QStringLiteral("酒泉市"), QStringLiteral("庆阳市"), QStringLiteral("定西市"), QStringLiteral("陇南市"), QStringLiteral("临夏州"), QStringLiteral("甘南州")}},
        {QStringLiteral("青海省"), {QStringLiteral("西宁市"), QStringLiteral("海东市"), QStringLiteral("海北州"), QStringLiteral("黄南州"), QStringLiteral("海南州"), QStringLiteral("果洛州"), QStringLiteral("玉树州"), QStringLiteral("海西州")}},
        {QStringLiteral("宁夏回族自治区"), {QStringLiteral("银川市"), QStringLiteral("石嘴山市"), QStringLiteral("吴忠市"), QStringLiteral("固原市"), QStringLiteral("中卫市")}},
        {QStringLiteral("新疆维吾尔自治区"), {QStringLiteral("乌鲁木齐市"), QStringLiteral("克拉玛依市"), QStringLiteral("吐鲁番市"), QStringLiteral("哈密市"), QStringLiteral("昌吉州"), QStringLiteral("博尔塔拉州"), QStringLiteral("巴音郭楞州"), QStringLiteral("阿克苏地区"), QStringLiteral("克孜勒苏州"), QStringLiteral("喀什地区"), QStringLiteral("和田地区"), QStringLiteral("伊犁州"), QStringLiteral("塔城地区"), QStringLiteral("阿勒泰地区")}},
        {QStringLiteral("香港特别行政区"), {QStringLiteral("香港特别行政区")}},
        {QStringLiteral("澳门特别行政区"), {QStringLiteral("澳门特别行政区")}},
        {QStringLiteral("台湾省"), {QStringLiteral("台北市"), QStringLiteral("新北市"), QStringLiteral("桃园市"), QStringLiteral("台中市"), QStringLiteral("台南市"), QStringLiteral("高雄市"), QStringLiteral("基隆市"), QStringLiteral("新竹市"), QStringLiteral("嘉义市")}},
    };
    return data;
}

QStringList citiesOfProvince(const QString& province)
{
    for (const auto& entry : provinceData())
    {
        if (entry.first == province)
        {
            return entry.second;
        }
    }
    return {};
}

// 创建“标签 + 控件（+ 右侧计数）”的表单行
QWidget* createFormRow(QWidget* parent, const QString& label, QWidget* editor, QWidget* trailing = nullptr)
{
    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto* labelText = new ElaText(label, row);
    labelText->setTextPixelSize(kLabelPixelSize);
    labelText->setFixedWidth(kLabelWidth);
    labelText->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    editor->setFixedHeight(kControlHeight);
    layout->addWidget(labelText);
    layout->addWidget(editor, 1);
    if (trailing)
    {
        layout->addWidget(trailing);
    }
    return row;
}

// 主题主色按钮（与登录窗、裁剪窗一致）
void applyPrimaryButtonStyle(ElaPushButton* button)
{
    button->setBorderRadius(6);
    button->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, PrimaryNormal));
    button->setLightHoverColor(ElaThemeColor(ElaThemeType::Light, PrimaryHover));
    button->setLightPressColor(ElaThemeColor(ElaThemeType::Light, PrimaryPress));
    button->setLightTextColor(Qt::white);
    button->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, PrimaryNormal));
    button->setDarkHoverColor(ElaThemeColor(ElaThemeType::Dark, PrimaryHover));
    button->setDarkPressColor(ElaThemeColor(ElaThemeType::Dark, PrimaryPress));
    button->setDarkTextColor(Qt::black);
}
} // namespace

Ywa_ProfileDialog::Ywa_ProfileDialog(QWidget* parent)
    : ElaDialog(parent)
{
    setWindowTitle(QStringLiteral("编辑资料"));
    setWindowIcon(QIcon(QStringLiteral(":/logos/WA.ico")));
    setIsFixedSize(true);
    setWindowModality(Qt::ApplicationModal);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    initUi();
}

Ywa_ProfileDialog::~Ywa_ProfileDialog() = default;

/**
 * @brief 构建编辑资料界面：圆形头像 + 资料表单 + 底部按钮
 */
void Ywa_ProfileDialog::initUi()
{
    // 顶部留出 Ela 标题栏高度
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(28, 56, 28, 22);
    mainLayout->setSpacing(10);

    // 圆形头像（悬停显示相机遮罩，点击选择并裁剪本地图片）
    _avatarPicker = new Ywa_AvatarPicker(108, this);
    mainLayout->addWidget(_avatarPicker, 0, Qt::AlignHCenter);
    mainLayout->addSpacing(4);

    // 昵称（36 字上限 + 计数）
    _nicknameEdit = new ElaLineEdit(this);
    _nicknameEdit->setMaxLength(kNicknameMaxLength);
    _nicknameEdit->setPlaceholderText(QStringLiteral("请输入昵称"));
    _nicknameCount = new ElaText(this);
    _nicknameCount->setTextPixelSize(12);
    _nicknameCount->setFixedWidth(kCounterWidth);
    _nicknameCount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    mainLayout->addWidget(createFormRow(this, QStringLiteral("昵称"), _nicknameEdit, _nicknameCount));

    // 个性签名（80 字上限 + 计数，可为空）
    _signatureEdit = new ElaLineEdit(this);
    _signatureEdit->setMaxLength(kSignatureMaxLength);
    _signatureEdit->setPlaceholderText(QStringLiteral("写一句个性签名（可留空）"));
    _signatureCount = new ElaText(this);
    _signatureCount->setTextPixelSize(12);
    _signatureCount->setFixedWidth(kCounterWidth);
    _signatureCount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    mainLayout->addWidget(createFormRow(this, QStringLiteral("个签"), _signatureEdit, _signatureCount));

    // 性别
    _genderBox = new ElaComboBox(this);
    _genderBox->addItems({QStringLiteral("保密"), QStringLiteral("男"), QStringLiteral("女")});
    mainLayout->addWidget(createFormRow(this, QStringLiteral("性别"), _genderBox));

    // 生日（Ela 日历选择器；组件默认固定宽 120，这里解除宽度限制让它铺满整行）
    _birthdayPicker = new ElaCalendarPicker(this);
    _birthdayPicker->setMinimumWidth(0);
    _birthdayPicker->setMaximumWidth(QWIDGETSIZE_MAX);
    _birthdayPicker->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    mainLayout->addWidget(createFormRow(this, QStringLiteral("生日"), _birthdayPicker));

    // 国家
    _countryBox = new ElaComboBox(this);
    _countryBox->addItems({QStringLiteral("中国"),
                           QStringLiteral("美国"),
                           QStringLiteral("日本"),
                           QStringLiteral("韩国"),
                           QStringLiteral("英国"),
                           QStringLiteral("法国"),
                           QStringLiteral("德国"),
                           QStringLiteral("加拿大"),
                           QStringLiteral("澳大利亚"),
                           QStringLiteral("新加坡"),
                           QStringLiteral("其他")});
    mainLayout->addWidget(createFormRow(this, QStringLiteral("国家"), _countryBox));

    // 省份 + 地区（同一行并排，联动）
    auto* regionRow = new QWidget(this);
    auto* regionLayout = new QHBoxLayout(regionRow);
    regionLayout->setContentsMargins(0, 0, 0, 0);
    regionLayout->setSpacing(8);

    auto* provinceLabel = new ElaText(QStringLiteral("省份"), regionRow);
    provinceLabel->setTextPixelSize(kLabelPixelSize);
    provinceLabel->setFixedWidth(kLabelWidth);

    _provinceBox = new ElaComboBox(regionRow);
    _provinceBox->setFixedHeight(kControlHeight);

    auto* regionLabel = new ElaText(QStringLiteral("地区"), regionRow);
    regionLabel->setTextPixelSize(kLabelPixelSize);
    regionLabel->setFixedWidth(32);

    _regionBox = new ElaComboBox(regionRow);
    _regionBox->setFixedHeight(kControlHeight);

    regionLayout->addWidget(provinceLabel);
    regionLayout->addWidget(_provinceBox, 1);
    regionLayout->addWidget(regionLabel);
    regionLayout->addWidget(_regionBox, 1);
    mainLayout->addWidget(regionRow);

    mainLayout->addStretch(1);

    // 底部按钮：更换账号 / 取消 / 保存
    auto* buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(10);

    _changeAccountButton = new ElaPushButton(QStringLiteral("更换账号"), this);
    _changeAccountButton->setFixedHeight(36);

    _cancelButton = new ElaPushButton(QStringLiteral("取消"), this);
    _cancelButton->setFixedHeight(36);
    _cancelButton->setFixedWidth(92);

    _saveButton = new ElaPushButton(QStringLiteral("保存"), this);
    _saveButton->setFixedHeight(36);
    _saveButton->setFixedWidth(92);
    applyPrimaryButtonStyle(_saveButton);

    buttonRow->addWidget(_changeAccountButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(_cancelButton);
    buttonRow->addWidget(_saveButton);
    mainLayout->addLayout(buttonRow);

    // 交互连接
    connect(_avatarPicker, &Ywa_AvatarPicker::browseRequested, this, &Ywa_ProfileDialog::onBrowseAvatar);
    connect(_nicknameEdit, &QLineEdit::textChanged, this, [this](const QString&) {
        updateNicknameCounter();
    });
    connect(_signatureEdit, &QLineEdit::textChanged, this, [this](const QString&) {
        updateSignatureCounter();
    });
    connect(_countryBox, &QComboBox::currentIndexChanged, this, [this](int) {
        onCountryChanged();
    });
    connect(_provinceBox, &QComboBox::currentIndexChanged, this, [this](int) {
        onProvinceChanged();
    });
    connect(_changeAccountButton, &ElaPushButton::clicked, this, [this]() {
        Q_EMIT changeAccountRequested();
    });
    connect(_cancelButton, &ElaPushButton::clicked, this, [this]() {
        reject();
    });
    connect(_saveButton, &ElaPushButton::clicked, this, &Ywa_ProfileDialog::onSave);

    setFixedSize(kDialogWidth, kDialogHeight);
}

/**
 * @brief 把当前登录用户的资料与头像加载到界面
 */
void Ywa_ProfileDialog::loadFromCurrentUser()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    const Ywa_UserManager::UserProfile profile = manager->currentProfile();

    _nicknameEdit->setText(profile.nickname);
    _signatureEdit->setText(profile.signature);

    const int genderIndex = _genderBox->findText(profile.gender);
    _genderBox->setCurrentIndex(genderIndex >= 0 ? genderIndex : 0);

    QDate birthday = QDate::fromString(profile.birthday, QStringLiteral("yyyy-MM-dd"));
    if (!birthday.isValid())
    {
        birthday = QDate(2000, 1, 1);
    }
    _birthdayPicker->setSelectedDate(birthday);

    const int countryIndex = _countryBox->findText(profile.country);
    {
        // 先屏蔽信号，重建完省份 / 地区后再按资料恢复选中项
        const QSignalBlocker countryBlocker(_countryBox);
        _countryBox->setCurrentIndex(countryIndex >= 0 ? countryIndex : 0);
    }
    onCountryChanged();

    if (_provinceBox->isEnabled())
    {
        const int provinceIndex = _provinceBox->findText(profile.province);
        if (provinceIndex >= 0)
        {
            const QSignalBlocker provinceBlocker(_provinceBox);
            _provinceBox->setCurrentIndex(provinceIndex);
        }
        onProvinceChanged();
        const int regionIndex = _regionBox->findText(profile.region);
        if (regionIndex >= 0)
        {
            const QSignalBlocker regionBlocker(_regionBox);
            _regionBox->setCurrentIndex(regionIndex);
        }
    }

    // 头像：有已保存的头像文件则显示，否则显示默认占位图
    _pendingAvatar = QImage();
    _hasPendingAvatar = false;
    const QString avatarPath = manager->avatarFilePath();
    if (!avatarPath.isEmpty() && QFileInfo::exists(avatarPath))
    {
        _avatarPicker->setAvatarImage(QImage(avatarPath));
    }
    else
    {
        _avatarPicker->setAvatarImage(QImage());
    }

    updateNicknameCounter();
    updateSignatureCounter();
}

/**
 * @brief 点击头像：选择本地图片 → 打开裁剪弹窗 → 暂存裁剪结果
 */
void Ywa_ProfileDialog::onBrowseAvatar()
{
    const QString startDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString filePath = QFileDialog::getOpenFileName(this,
                                                          QStringLiteral("选择头像图片"),
                                                          startDir,
                                                          QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (filePath.isEmpty())
    {
        return;
    }

    const QImage image(filePath);
    if (image.isNull())
    {
        ElaMessageBar::warning(ElaMessageBarType::Top,
                               QStringLiteral("无法读取图片"),
                               QStringLiteral("所选文件不是有效的图片，请重新选择"),
                               kMessageDisplayMsec,
                               this);
        return;
    }

    Ywa_AvatarCropDialog cropDialog(image, this);
    if (cropDialog.exec() != QDialog::Accepted)
    {
        return;
    }
    const QImage cropped = cropDialog.croppedImage();
    if (cropped.isNull())
    {
        return;
    }

    // 暂存裁剪结果，点击“保存”后才写入图片目录
    _pendingAvatar = cropped;
    _hasPendingAvatar = true;
    _avatarPicker->setAvatarImage(cropped);
}

/**
 * @brief 保存资料：头像写入图片目录，资料交给 Ywa_UserManager 持久化
 */
void Ywa_ProfileDialog::onSave()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    Ywa_UserManager::UserProfile profile = manager->currentProfile();
    profile.nickname = _nicknameEdit->text();
    profile.signature = _signatureEdit->text();
    profile.gender = _genderBox->currentText();
    profile.birthday = _birthdayPicker->getSelectedDate().toString(QStringLiteral("yyyy-MM-dd"));
    profile.country = _countryBox->currentText();
    profile.province = _provinceBox->currentIndex() > 0 ? _provinceBox->currentText() : QString();
    profile.region = _regionBox->currentIndex() > 0 ? _regionBox->currentText() : QString();

    const QString oldAvatarFileName = profile.avatarFileName;
    QString newAvatarFileName = oldAvatarFileName;
    if (_hasPendingAvatar)
    {
        const QString savedName = config->saveAvatarImage(_pendingAvatar, manager->currentUsername());
        if (savedName.isEmpty())
        {
            ElaMessageBar::warning(ElaMessageBarType::Top,
                                   QStringLiteral("头像保存失败"),
                                   QStringLiteral("无法写入图片目录，请检查目录权限或到设置页更换图片目录"),
                                   kMessageDisplayMsec,
                                   this);
            return;
        }
        newAvatarFileName = savedName;
    }
    profile.avatarFileName = newAvatarFileName;

    if (!manager->updateProfile(profile))
    {
        // 资料保存失败时清理刚写入的新头像文件，避免留下孤立文件
        if (newAvatarFileName != oldAvatarFileName)
        {
            QFile::remove(QDir(config->imageDir()).filePath(newAvatarFileName));
        }
        ElaMessageBar::warning(ElaMessageBarType::Top,
                               QStringLiteral("保存失败"),
                               manager->lastError(),
                               kMessageDisplayMsec,
                               this);
        return;
    }

    // 保存成功后删除旧头像文件
    if (!oldAvatarFileName.isEmpty() && oldAvatarFileName != newAvatarFileName)
    {
        QFile::remove(QDir(config->imageDir()).filePath(oldAvatarFileName));
    }

    _pendingAvatar = QImage();
    _hasPendingAvatar = false;
    accept();
    Q_EMIT profileSaved();
}

/**
 * @brief 国家变更：只有中国启用省份 / 地区联动
 */
void Ywa_ProfileDialog::onCountryChanged()
{
    const bool isChina = _countryBox->currentText() == QStringLiteral("中国");
    _provinceBox->setEnabled(isChina);
    _regionBox->setEnabled(isChina);

    {
        const QSignalBlocker blocker(_provinceBox);
        _provinceBox->clear();
        _provinceBox->addItem(QStringLiteral("请选择"), QString());
        if (isChina)
        {
            for (const auto& entry : provinceData())
            {
                _provinceBox->addItem(entry.first, entry.first);
            }
        }
        _provinceBox->setCurrentIndex(0);
    }
    {
        const QSignalBlocker blocker(_regionBox);
        _regionBox->clear();
        _regionBox->addItem(QStringLiteral("请选择"), QString());
    }
}

/**
 * @brief 省份变更：按所选省份重建地区（城市）下拉列表
 */
void Ywa_ProfileDialog::onProvinceChanged()
{
    const QSignalBlocker blocker(_regionBox);
    _regionBox->clear();
    _regionBox->addItem(QStringLiteral("请选择"), QString());
    if (_provinceBox->currentIndex() > 0)
    {
        const QStringList cities = citiesOfProvince(_provinceBox->currentText());
        for (const QString& city : cities)
        {
            _regionBox->addItem(city, city);
        }
    }
    _regionBox->setCurrentIndex(0);
}

void Ywa_ProfileDialog::updateNicknameCounter()
{
    _nicknameCount->setText(QStringLiteral("%1/%2").arg(_nicknameEdit->text().length()).arg(kNicknameMaxLength));
}

void Ywa_ProfileDialog::updateSignatureCounter()
{
    _signatureCount->setText(QStringLiteral("%1/%2").arg(_signatureEdit->text().length()).arg(kSignatureMaxLength));
}
