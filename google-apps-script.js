/***** CONFIG *****/
const SHEET_ID   = '1KDJblYZZv11UeJkzt-j05NeDuw34hq3XqfE5cqcOBpU'; // ใส่ ID จาก URL ระหว่าง /d/ และ /edit
const SHEET_NAME = 'Record';                    // ชื่อ Sheet (Row 1 เป็น Header)

/***** MAIN *****/
function doPost(e) {
  try {
    if (!e || !e.postData || !e.postData.contents) {
      return jsonErr('No post data');
    }

    // 1) แปลง JSON จาก ESP32
    const data = JSON.parse(e.postData.contents);

    // 2) เปิด Sheet + อ่าน Headers
    const sh = SpreadsheetApp.openById(SHEET_ID).getSheetByName(SHEET_NAME);
    const headers = sh.getRange(1, 1, 1, sh.getLastColumn()).getValues()[0];

    // 3) สร้าง row ตาม headers
    const row = headers.map(h => (h in data ? data[h] : ''));

    // 4) เช็คว่ามี ID ซ้ำไหม (ถ้ามี ID column)
    const idColIdx = headers.indexOf('ID');
    if (idColIdx !== -1 && data.ID) {
      const idCol = idColIdx + 1;
      const n = Math.max(sh.getLastRow() - 1, 0);
      if (n > 0) {
        const ids = sh.getRange(2, idCol, n, 1).getValues().flat();
        const found = ids.indexOf(data.ID);
        if (found !== -1) {
          const targetRow = found + 2;
          sh.getRange(targetRow, 1, 1, headers.length).setValues([row]);
          return textOK();
        }
      }
    }

    // 5) ไม่ซ้ำ = เพิ่มแถวใหม่
    sh.appendRow(row);

    // 6) ส่งกลับ
    return textOK();

  } catch (err) {
    return jsonErr(String(err));
  }
}

/***** OPTIONAL: รองรับ GET request *****/
function doGet() {
  return textOK();
}

/***** HELPERS *****/
function textOK() {
  return ContentService.createTextOutput('OK').setMimeType(ContentService.MimeType.TEXT);
}

function jsonOK() {
  return ContentService.createTextOutput(JSON.stringify({ ok: true })).setMimeType(ContentService.MimeType.JSON);
}

function jsonErr(msg) {
  return ContentService.createTextOutput(JSON.stringify({ ok: false, error: msg })).setMimeType(ContentService.MimeType.JSON);
}

function textErr(msg) {
  return ContentService.createTextOutput(msg).setMimeType(ContentService.MimeType.TEXT);
}