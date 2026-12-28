#ifndef YWA_PROFILEDIALOG_H
#define YWA_PROFILEDIALOG_H

#include <QImage>

#include "ElaDialog.h"

class ElaCalendarPicker;
class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class ElaText;
class Ywa_AvatarPicker;

/**
 * @brief 编辑资料弹窗（已登录后点击左上角用户卡片弹出）
 * @details 布局：顶部圆形头像（点击选择 / 裁剪本地图片），下方依次为
 *          昵称（带字数）、个签（带字数）、性别、生日、国家、省份 + 地区；
 *          底部为“更换账号 / 取消 / 保存”。
 */
class Ywa_ProfileDialog : public ElaDialog
{
    Q_OBJECT

public:
    explicit Ywa_ProfileDialog(QWidget* parent = nullptr);
    ~Ywa_ProfileDialog() override;

    // 打开前调用：把当前登录用户的资料加载到界面
    void loadFromCurrentUser();

Q_SIGNALS:
    void profileSaved();
    void changeAccountRequested();

private:
    void initUi();
    void onBrowseAvatar();
    void onSave();
    void onCountryChanged();
    void onProvinceChanged();
    void updateNicknameCounter();
    void updateSignatureCounter();

    Ywa_AvatarPicker* _avatarPicker{nullptr};
    ElaLineEdit* _nicknameEdit{nullptr};
    ElaText* _nicknameCount{nullptr};
    ElaLineEdit* _signatureEdit{nullptr};
    ElaText* _signatureCount{nullptr};
    ElaComboBox* _genderBox{nullptr};
    ElaCalendarPicker* _birthdayPicker{nullptr};
    ElaComboBox* _countryBox{nullptr};
    ElaComboBox* _provinceBox{nullptr};
    ElaComboBox* _regionBox{nullptr};
    ElaPushButton* _changeAccountButton{nullptr};
    ElaPushButton* _cancelButton{nullptr};
    ElaPushButton* _saveButton{nullptr};

    // 本次新裁剪的头像（保存资料时才写入图片目录）
    QImage _pendingAvatar;
    bool _hasPendingAvatar{false};
};

#endif // YWA_PROFILEDIALOG_H
