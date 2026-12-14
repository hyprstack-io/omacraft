import QtQuick
import "."

// Body text that can be selected and copied. Plain unless a caller opts into
// rich text: much of what's shown comes from Wazuh, scanned sites and email
// headers, and rich text would let that markup load remote images.
TextEdit {
    textFormat: TextEdit.PlainText
    readOnly: true
    selectByMouse: true
    wrapMode: Text.Wrap
    color: Style.text
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground
    font.pixelSize: 14
}
