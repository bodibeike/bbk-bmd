# 精品视频（com.eebbk.vtraining）内容接口

**结论：内容接口完全公开，无 token、无签名、无设备校验。视频是 CDN 直链，换任何手机/电脑/浏览器都能直接播。**

---

## 主机

```
https://video.eebbk.net/onlinelesson/      API
https://videocdn.eebbk.net/                视频 CDN（直链）
https://video-n002cdn.lewen.com/           封面图 CDN
```

P2P/迅雷那一套（`hpplay.cn`、`p2cdn.com`）只是加速，**不用它也能拿到完整地址**。

## 公共参数（每个请求都要带，但值随便填）

```
versionCode=4011200
versionName=4.1.12.0
deviceModel=A6
devicemodel=A6
deviceosversion=V1.2.2_230310
machineId=<任意值>        ← 实测 "TESTFAKE12345" / "00000000000000" / 空 全部可用
```

---

## 接口

### 1. 课程包目录（拿视频直链的主入口）

```
GET /onlinelesson/appCoursePackage/getSingleCourseCatalog
    ?coursePackageId=4453&putAwayTime=1723564800000&soldOutTime=0
```

返回 `resultData[]`，每项含：

```json
{
  "id": 328295,
  "name": "自我介绍_赵林风.avi",
  "shortName": "自我介绍",
  "teacherNo": "MS443",
  "time": 633000,
  "imageUrl": "https://video-n002cdn.lewen.com/bbk-n002/file/.../xxx.jpg",
  "videoUrl": "https://videocdn.eebbk.net/6e295b0466e327dc20b02baecea3b1ba.avi"
}
```

`videoUrl` 就是成品视频，直接 HTTP GET 即可。

### 2. 年级导航

```
GET /onlinelesson/syncCoursepackage/getGradeNavigation
→ resultData: 一年级…（含 termName 上下学期）
```

### 3. 学科 / 章节导航

```
GET /onlinelesson/syncCoursepackage/v2/getSyncCourseNavigation
    ?termId=0&gradeId=8&sectionId=2&publisherId=22&subjectId=7&electiveCourse=
```

### 4. 短视频

```
GET /onlinelesson/shortVideoCollection/v2/getSubjectNavigation?gradeId=8&termId=0
→ 推荐 / 数学 / …（shortVideoVoList）
GET /onlinelesson/shortVideoCollection/getShortVideoPublisherList?gradeId=8&termId=0&subjectId=3
GET /onlinelesson/shortVideoCollection/getSubjectCollectionTypes?gradeId=8&termId=0&subjectId=3&publisherId=null
```

### 5. 用户信息

```
GET /onlinelesson/userInfo/getUserInfo?machineId=xxx
→ {grade:"八年级", headPortrait:..., ...}   （注意：这个接口真会返回本机绑定的用户资料）
```

### 6. 其它

```
GET  /onlinelesson/appConfig/p2pValidate                         → true
GET  /onlinelesson/desktop/getRecommends?gradeId=3&pageSize=10&videoId=&pageNum=1&subjectId=1&termId=0
GET  /onlinelesson/appExercises/getExerciseVideoInfo?parameter={"coursepackageId":"7960","putawayTime":"..."}
GET  /onlinelesson/appExercises/getIntroductionOrHandoutByHtml?coursePackageId=7960&videoId=31393994
GET  /onlinelesson/appExercises/getcoursepackagestudyresults?coursePackageId=4453
GET  /onlinelesson/newCurriculumCoursePackage/getExerciseVideoInfo?parameter={...}
GET  /onlinelesson/getTafterUserAnswerRecord?coursePackageId=4453
```

`desktop/getRecommends` 单独测试会 500，需要带上 App 实际请求里的完整参数集。

---

## 实测记录

```
getGradeNavigation                    → 200  {"code":"B200000","resultData":[一年级,二年级,…]}
p2pValidate                           → 200  {"resultData":true}
getUserInfo?machineId=7H1702A02822M   → 200  {"grade":"八年级", …}
getSubjectNavigation?gradeId=8        → 200  [推荐, 数学, …]
getSingleCourseCatalog?coursePackageId=4453 → 200  8 条视频
machineId=TESTFAKE12345               → 200  8 条（伪造有效）
machineId=00000000000000              → 200  8 条
machineId=（空）                       → 200  8 条
```

视频直链实测：

```
GET https://videocdn.eebbk.net/6e295b0466e327dc20b02baecea3b1ba.avi
→ 206 Partial Content  video/x-msvideo  26853727 bytes（26.8MB）

GET https://videocdn.eebbk.net/889560cba1ee0793f32fb5bd1aeff4f2.mp4
→ 206 Partial Content  video/mp4        65419536 bytes（65.4MB）
```

支持 Range，可拖拽、可断点续传、可多线程下载。

---

## 换手机怎么用

不需要 APK，不需要模拟 EBBK 环境：

1. 任何手机浏览器打开 `https://videocdn.eebbk.net/xxx.mp4` 就能播
2. 想要列表就调 `getSingleCourseCatalog`，参数照上面抄
3. 用 `eebbk_fetch.py` 批量拉目录、下载

`BPK` 加密只保护客户端本身，**它保护的不是内容** —— 内容裸挂在 CDN 上。

## 已知课程包 ID

从本机缓存和数据库里提取到的：

```
4453    （8 个视频，含 自我介绍 / 光的直线传播 等）
7960    31393942 新学期寄语
8059    31734365
1599
```

年级 1-9、学科 1-N、出版社 ID 可通过导航接口遍历拿到全量。
