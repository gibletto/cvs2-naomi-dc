/*
 * menu_words.c  The menus' words in Japanese (UTF-8), found by their English
 */

#include <stdio.h>
#include <string.h>

#include "menu_words.h"
#include "naomi_host.h"

static const char* const ja[][2] = {
    /* keys, and what they do */
    { "UP/DOWN", "上下" }, { "LEFT/RIGHT", "左右" }, { "BUTTON-1", "ボタン1" }, { "BUTTON-2", "ボタン2" },
    { "BACK", "戻る" }, { "CHOOSE", "選択" }, { "SELECT", "決定" }, { "CHANGE", "変更" },
    { "KEEP PLAYING", "ゲームを続ける" },
    { "STOP", "やめる" }, { "HOST", "部屋を作る" }, { "JOIN", "参加する" }, { "NEXT", "次へ" },
    { "CANCEL", "キャンセル" },
    { "TRY AGAIN", "もう一度" }, { "DONE", "閉じる" }, { "PAGE", "ページ" }, { "LETTER", "文字" }, { "MOVE", "移動" },
    { "TAKE ONE BACK", "1つ消す" }, { "USE THIS PC'S BROWSER", "このPCのブラウザで開く" }, { "COPY", "コピー" },
    { "PASTE", "貼り付け" },
    { "ENTER", "決定" },
    /* the lobby */
    { "PLAY ONLINE", "オンライン対戦" },
    { "SCAN THIS WITH", "スマートフォンで" }, { "YOUR PHONE TO", "読み取って" }, { "SIGN IN", "ログイン" },
    { "OR OPEN", "または次のページで" },
    { "AND TYPE", "コードを入力" }, { "ONLY ONCE ON", "この機器では" }, { "THIS DEVICE", "最初の一度だけです" },
    { "HOST A GAME", "対戦相手を募集" }, { "STOP HOSTING", "募集をやめる" },
    { "WAITING FOR A PLAYER", "対戦相手を待っています" },
    { "PRIVATE LOBBY", "プライベート" }, { "CODE %s", "コード %s" },
    { "MAKE ONE, OR JOIN A FRIEND'S", "作成する、または友達のロビーに参加" },
    { "PLAYERS", "プレイヤー" }, { "PLAYERS (%d)", "プレイヤー (%d)" }, { "PLAYERS (%d OF %d)", "プレイヤー (%d/%d)" },
    { "NOBODY ELSE IS HERE YET", "まだ誰もいません" },
    { "GIVE YOUR FRIENDS THE CODE OR THE COMBO", "友達にコードかコンボを教えてください" },
    { "YOU CAN KEEP PLAYING WHILE YOU WAIT", "待っている間もゲームを続けられます" },
    { "HOST A GAME, AND KEEP PLAYING WHILE YOU WAIT", "募集すると、ゲームを続けながら待てます" },
    { "HOSTING", "募集中" }, { "IDLE", "待機中" }, { "BUSY", "取込中" }, { "PLAYING", "対戦中" },
    { "IGNORED", "無視中" },
    { "ARCADE", "AC版" }, { "DC", "DC版" }, { "DC EN", "DC英語" }, { "US", "北米版" },
    { "ROLLBACK", "ロールバック" }, { "DELAY", "ディレイ方式" },
    { "YOUR SETTINGS", "設定" }, { "MODE", "通信方式" }, { "INPUT DELAY", "入力遅延" },
    { "CHALLENGES", "対戦の申し込み" }, { "CONNECTION", "接続" },
    { "ON", "オン" }, { "OFF", "オフ" }, { "DIRECT", "直接" }, { "RELAY", "中継" },
    { "AUTO", "自動" }, { "AUTO (PREFER DELAY)", "自動（遅延優先）" },
    { "AUTO (PREFER ROLLBACK)", "自動（ロールバック優先）" },
    { "BEST FOR ONLINE PLAY", "オンライン対戦におすすめです" },
    { "FOR A WIRED LAN. BOTH PLAYERS GET IT", "有線LAN向けです。2人とも同じ方式になります" },
    { "SET FROM THE PING BEFORE EACH ROUND", "ラウンドごとにPINGに合わせて決めます" },
    { "MORE DELAY, FEWER CORRECTIONS", "遅延は増え、巻き戻しは減ります" },
    { "LESS DELAY, MORE CORRECTIONS", "遅延は減り、巻き戻しは増えます" },
    { "BOTH PLAYERS GET THE LONGER DELAY", "2人とも長い方の遅延になります" },
    { "ALWAYS %s FRAMES (ABOUT %d MS)", "常に%sフレーム（約%dミリ秒）" },
    { "OTHERS CAN ASK YOU TO PLAY WHEN YOU'RE NOT HOSTING", "募集していない時も、対戦を申し込まれます" },
    { "YOU SHOW AS BUSY UNLESS YOU HOST", "募集していない時は「取込中」と表示されます" },
    { "IF THEY CHOSE DIRECT TOO, YOU SEE EACH OTHER'S IP", "相手も直接なら、お互いのIPアドレスが見えます" },
    { "PLAYERS CAN'T SEE YOUR IP ADDRESS", "相手にIPアドレスは見えません" },
    { "MAKE ONE", "ロビーを作る" }, { "ENTER A CODE", "コードを入力" }, { "ENTER A COMBO", "コンボを入力" },
    { "LEAVE THIS LOBBY", "ロビーから出る" },
    { "YOUR FRIEND'S CODE", "友達のコード" }, { "UP/DOWN LETTER   LEFT/RIGHT MOVE", "上下 文字   左右 移動" },
    { "OR TYPE IT, OR CTRL+V TO PASTE", "キーボードかCTRL+Vでも入力できます" },
    { "YOUR FRIEND'S COMBO", "友達のコンボ" },
    { "THAT'S NOT A LOBBY'S COMBO. TRY AGAIN", "ロビーのコンボではありません。もう一度どうぞ" },
    { "USE THE BUTTONS YOU PLAY WITH", "普段のボタンで入力してください" },
    { "UP, DOWN, LEFT, RIGHT, PUNCHES, KICKS", "上下左右、パンチ、キック" },
    { "FRIENDS JOIN WITH THE CODE OR THE COMBO", "友達はコードかコンボで参加できます" },
    { "JUST FOR YOU AND YOUR FRIENDS:", "友達だけのロビーです" },
    { "ONLY PLAYERS WITH ITS CODE CAN JOIN", "コードを知っている人だけが参加できます" },
    { "CTRL+C COPIES BOTH", "CTRL+Cで両方コピー" },
    { "PLAY", "対戦する" }, { "NOT NOW", "今はしない" }, { "CHALLENGE", "対戦を申し込む" },
    { "IGNORE THIS SESSION", "今回だけ無視" },
    { "IGNORE FOREVER", "ずっと無視" }, { "STOP IGNORING", "無視をやめる" },
    { "KICK FROM LOBBY", "ロビーから退出させる" }, { "THEY CAN'T COME BACK TO THIS LOBBY", "このロビーには戻れなくなります" },
    { "FROM %s WANTS TO PLAY", "%sのプレイヤーから対戦の申し込み" }, { "%sWANTS TO PLAY", "%s対戦の申し込みです" },
    { "EUROPE", "ヨーロッパ" }, { "N AMERICA", "北米" }, { "S AMERICA", "南米" }, { "ASIA", "アジア" },
    { "OCEANIA", "オセアニア" }, { "AFRICA", "アフリカ" },
    { "PLAY ENDS YOUR CURRENT GAME", "対戦すると、今のゲームは終わります" },
    { "YOU NEED TO UPDATE (THEY HAVE %.10s)", "アップデートが必要です（相手は%.10s）" },
    { "THEY NEED TO UPDATE (THEY HAVE %.10s)", "相手側のアップデートが必要です（相手は%.10s）" },
    { "NEEDS THE SAME VERSION (THEIRS: %.10s)", "同じバージョンが必要です（相手は%.10s）" },
    { "%s, %s, %s", "%s、%s、%s" },
    { "CHALLENGING", "対戦を申し込んでいます" }, { "JOINING", "参加しています" },
    { "WAITING FOR THEM TO SAY YES", "相手の返事を待っています" },
    { "STARTING", "対戦を始めます" }, { "CONNECTING", "接続しています" },
    { "PING: RELAY (DIRECT)", "PING: 中継 (直接)" }, { "PING: RELAY ~%dMS (DIRECT ~%dMS)", "PING: 中継 ~%dMS (直接 ~%dMS)" },
    { "MUCH LOWER PING IF YOU BOTH CHOOSE DIRECT", "お互いに直接を選ぶと、PINGがずっと低くなります" },
    { "MUCH LOWER PING IF THEY CHOOSE DIRECT TOO", "相手も直接を選ぶと、PINGがずっと低くなります" },
    { "DIRECT SHOWS YOU EACH OTHER'S IP ADDRESS", "直接だと、お互いのIPアドレスが見えます" },
    { "THEY CHOSE DIRECT: MUCH LOWER PING", "相手は直接を希望。PINGがずっと低くなります" },
    { "THEY CHOSE DIRECT", "相手は直接接続を希望しています" }, { "YOU BOTH CHOSE DIRECT", "お互いに直接を選んでいます" },
    { "JOIN DIRECT", "直接接続で参加" }, { "CHALLENGE DIRECT", "直接接続で申し込む" },
    { "PLAY DIRECT", "直接接続で対戦" }, { "PLAY BY RELAY", "中継で対戦" },
    { "THE RELAY IS OFF", "中継サーバーは停止中です" },
    { "ASKING THEM TO PLAY DIRECTLY", "直接接続でよいか、相手に確認しています" },
    { "THE RELAY IS OFF. PLAY DIRECTLY?", "中継サーバーは停止中です。直接接続しますか？" },
    { "YOU'LL SEE EACH OTHER'S IP ADDRESS", "お互いのIPアドレスが見えます" }, { "DON'T PLAY", "対戦しない" },
    { "PLAY DIRECTLY", "直接接続で対戦" },
    { "IT ONLY GOES AHEAD IF THEY SAY YES TOO", "相手も同意した場合だけ対戦が始まります" },
    { "Connection lost. Trying again", "接続が切れました。再接続しています" },
    { "Couldn't reach the lobby", "ロビーに接続できませんでした" },
    { "Code and combo copied", "コードとコンボをコピーしました" },
    { "They're busy. Try again soon", "相手は取込中です。少し待ってからどうぞ" },
    /* matches to watch */
    { "%s, %s%s", "%s、%s%s" },
    { "WATCH", "観戦する" }, { "LIVE", "対戦中" }, { "LIVE (%d)", "対戦中 (%d)" }, { ", %d WATCHING", "、%d人が観戦中" },
    { "ANONYMOUS", "匿名" }, { "SPECTATORS", "観戦" },
    { "OTHERS CAN WATCH YOUR MATCHES IF YOU BOTH ALLOW IT", "2人とも許可すると、ほかの人が観戦できます" },
    { "REPLAYS", "リプレイ" }, { "REPLAYS (%d OF %d)", "リプレイ (%d/%d)" }, { "WATCH MATCHES PLAYED HERE", "終わった対戦を見る" },
    { "LOADING", "読み込み中" }, { "NO REPLAYS YET", "まだリプレイはありません" },
    { "%d MIN AGO", "%d分前" }, { "%d H AGO", "%d時間前" }, { "%d D AGO", "%d日前" },
    { "%s, FROM GAME < %d > OF %d", "%s、< %d >試合目から (全%d試合)" },
    { "START TO PAUSE, HOLD START TO RESTART", "スタートで一時停止、長押しで最初から" },
    { "LEFT TO REWIND, RIGHT TO SKIP, UP FOR THE TIME", "左で巻き戻し、右でスキップ、上で時間を表示" },
    { "LEFT/RIGHT: 10 SECONDS, HOLD TO GO FASTER", "左右で10秒移動、長押しで加速" },
    { "WITH AN ATTACK BUTTON: 30 SECONDS", "パンチかキックを押しながらだと30秒" },
    { "UP: SHOW THE TIME", "上で時間を表示" },
    { "HOLD START TO RESTART, HOLD DOWN TO LEAVE", "スタート長押しで最初から、下を長押しで終了" },
    { "HOLD DOWN TO LEAVE", "下を長押しで終了" },
    { "NOBODY CAN WATCH YOUR MATCHES", "あなたの対戦は観戦できません" },
    { "A FEW SECONDS BEHIND LIVE", "数秒遅れで表示されます" },
    { "GETTING THE MATCH", "対戦を読み込んでいます" }, { "CATCHING UP", "最新の場面まで早送りしています" },
    { "The match is over.", "対戦が終わりました。" }, { "The replay has ended.", "リプレイが終わりました。" },
    { "This match can't be shown any further: it was played on another version of the game.",
      "別のバージョンで行われた対戦のため、これ以上は再生できません。" },
    { "This match needs a newer version of the game: update to watch it.",
      "この対戦を見るには、ゲームの新しいバージョンが必要です。更新してください。" },
    { "This match can't be watched any more.", "この対戦は、もう観戦できません。" },
    { "This match uses a different disc", "この対戦は、別のディスクで行われています" },
    { "This match uses a different ROM", "この対戦は、別のROMで行われています" },
    { "Your disc or ROM couldn't be read", "ディスクまたはROMを読み込めません" },
    { "Too many are watching this match.", "この対戦の観戦者がいっぱいです。" },
    { "The connection was lost.", "接続が切れました。" },
    { "Sign in first: choose PLAY ONLINE, then try again.", "先に「オンライン対戦」からログインしてください。" },
    /* the F1 menu's NETPLAY tab */
    { "CONTROLS", "操作" }, { "SETTINGS", "設定" }, { "DISPLAY", "画面" }, { "NETPLAY", "ネット対戦" },
    { "OPTIONS", "設定" },
    { "JOIN ON THIS NETWORK", "同じネットワークで参加" }, { "JOIN WITH CODE OR IP", "コードかIPで参加" },
    { "SHOW STATS", "対戦中の表示" },
    { "NONE", "なし" }, { "NAMES", "名前" }, { "NAMES AND PING", "名前とPING" }, { "ALL", "すべて" },
    { "FIND SOMEONE TO PLAY", "ロビーで対戦相手を探します" },
    { "TYPE OR CTRL+V   A ON A PAD EDITS", "キーボードかCTRL+V、パッドはAで入力" },
    { "NAMES, PING, ROLLBACK (R) AND DELAY (D)", "名前、PING、巻き戻し(R)、遅延(D)を" },
    { "AT THE TOP OF THE SCREEN IN A MATCH", "対戦中に画面の上に表示します" },
    { "WEB LINKS", "WEBリンク" }, { "THAT COULDN'T BE CHANGED", "変更できませんでした" },
    { "ON: DECOMP-LOBBY.COM CAN OPEN THIS GAME", "オンにすると、サイトからこのゲームの" },
    { "IN THE LOBBY. IT NEVER JOINS A MATCH", "ロビーを開けます。対戦は始まりません" },
    { "PASTE OR TYPE A CODE", "コードを入力するか貼り付けてください" },
    { "NOT A CODE OR IP:PORT", "コードかIP:PORTではありません" },
    /* connecting */
    { "CONNECTING...", "接続しています…" },
    { "STILL TRYING. SOME ROUTERS BLOCK THIS.", "接続中です。ルーターによっては繋がりません。" },
    { "STILL TRYING. SOME ROUTERS BLOCK DIRECT PLAY.", "接続中です。ルーターによっては直接接続できません。" },
    { "THE RELAY CAN HELP: CANCEL, THEN PLAY BY RELAY.", "うまくいかない時は、中継で対戦してください。" },
    { "CONNECTING TO", "接続しています" }, { "BOTH NEED THE SAME RELEASE", "2人とも同じバージョンが必要です" },
    { "STILL TRYING. SOME ROUTERS BLOCK THIS", "接続中です。ルーターによっては繋がりません" },
    { "BOTH NEED THE SAME RELEASE.", "2人とも同じバージョンが必要です。" }, { "YOUR CODE", "あなたのコード" },
    { "GETTING IT...", "取得しています…" },
    { "NONE (NET_STUN IS OFF)", "なし（NET_STUNがオフ）" },
    { "THEIR CODE, IF THEY CAN'T JOIN", "相手が参加できない時は、相手のコード" },
    { "YOUR CODE, IF THE HOST ASKS", "あなたのコード（相手に聞かれたら）" },
    { "A PLAYER HERE HAS ANOTHER VERSION.", "バージョンの違うプレイヤーがいます。" },
    { "A GAME HERE RUNS ANOTHER VERSION.", "バージョンの違うゲームがあります。" }, { "COPIED", "コピーしました" },
    { "LETTING THEM IN", "相手を通しています" },
    { "NOT A CODE", "コードではありません" }, { "BACK TO THE LOBBY", "ロビーに戻る" },
    { "BACK TO THE GAME", "ゲームに戻る" }, { "OK", "OK" },
    { "Waiting for the other player", "相手を待っています" },
    { "Looking for a game on this network", "同じネットワークのゲームを探しています" },
    { "Joining", "参加しています" },
    /* CONTROLS */
    { "PLAYER 1", "プレイヤー1" }, { "PLAYER 2", "プレイヤー2" }, { "NO CONTROLLER", "コントローラーなし" },
    { "KEYS AND BUTTONS", "キーとボタン" },
    { "UP", "上" }, { "DOWN", "下" }, { "LEFT", "左" }, { "RIGHT", "右" }, { "LIGHT PUNCH", "弱パンチ" },
    { "MEDIUM PUNCH", "中パンチ" },
    { "HEAVY PUNCH", "強パンチ" }, { "LIGHT KICK", "弱キック" }, { "MEDIUM KICK", "中キック" },
    { "HEAVY KICK", "強キック" },
    { "START", "スタート" }, { "COIN", "コイン" }, { "DEFAULT CONTROLS", "初期設定に戻す" },
    { "PRESS A KEY OR BUTTON", "キーかボタンを押してください" },
    { "FINISH", "終了" }, { "SKIP", "飛ばす" }, { "PLAYER", "プレイヤー" }, { "SET FROM HERE", "ここから設定" },
    { "DEFAULT", "初期設定" },
    { "EACH CONTROL IN TURN, DOWN TO COIN", "コインまで 順番に設定します" },
    { "SKIP F2/HOLD BACK   FINISH ESC/HOLD START", "F2/BACK長押し 飛ばす   ESC/START長押し 終了" },
    /* DISPLAY */
    { "SCREEN", "画面" }, { "TIMING", "タイミング" }, { "RENDERER", "レンダラー" }, { "PICTURE", "画質" },
    { "SPRITES", "スプライト" }, { "HUD", "ゲージ表示" },
    { "SCALE", "拡大" }, { "FULL SCREEN", "フルスクリーン" }, { "RATE", "速度" }, { "VSYNC", "垂直同期" }, { "VRR", "VRR" },
    { "%s FRAME", "%sフレーム" }, { "%s FRAMES", "%sフレーム" },
    { "NO VULKAN OR D3D12", "VULKAN、D3D12なし" }, { "NO OPENGL", "OPENGLなし" },
    { "NO GPU OR OPENGL", "GPU、OPENGLなし" },
    { "THE SDL3 BUILD'S", "SDL3版のみ" }, { "  (GPU ONLY)", "（GPUのみ）" }, { "  (AA GPU ONLY)", "（AAはGPUのみ）" },
    { "  (EXCLUSIVE ONLY)", "（排他モードのみ）" },
    { "exact", "正確" }, { "fast", "高速" }, { "lite+fast", "軽量+高速" }, { "fast+half", "高速+半分" },
    { "cvs2.cfg's", "cvs2.cfgの値" },
    { "auto", "自動" }, { "auto, aa 2x", "自動、AA 2X" }, { "auto, aa 3x", "自動、AA 3X" },
    { "auto, aa 4x", "自動、AA 4X" }, { "1x, the arcade's", "1X、アーケードと同じ" },
    { "%s: %d by %d%s", "%s：%d×%d%s" },
    { "sharp", "くっきり" }, { "smooth", "なめらか" }, { "pixel", "ドット" }, { "arcade", "アーケード" },
    { "arcade15", "アーケード15" }, { "dc", "DC版" },
    { "integer, pillars", "整数倍、壁紙あり" }, { "integer, black", "整数倍、黒" }, { "fit, pillars", "最大、壁紙あり" },
    { "fit, black", "最大、黒" }, { "stretch", "引き伸ばし" },
    { "DESKTOP", "デスクトップ" }, { "EXCLUSIVE", "排他モード" }, { "on", "オン" }, { "off", "オフ" },
    { " (ON)", "（オン）" }, { " (OFF)", "（オフ）" },
    /* SOUND */
    { "SOUND", "音声" }, { "LIMIT", "音割れ防止" }, { "OUTPUT", "出力先" }, { "sound: MODE", "出力方式" },
    { "VOLUME", "音量" }, { "default", "標準" }, { "N/A: ", "使用不可：" },
    { "SHARED", "共有" }, { "SHARED (exclusive refused)", "共有（排他モード不可）" },
    /* SETTINGS */
    { "GAME", "ゲーム" }, { "PALETTES", "カスタムカラー" }, { "all", "全員" }, { "mine", "自分のみ" },
    { "FREE PLAY", "フリープレイ" }, { "UNLOCK BOSSES", "ボス解禁" },
    { "MATCH TYPE*", "対戦形式*" }, { "MATCH TYPE", "対戦形式" }, { "RATIO", "レシオ" }, { "SINGLE", "シングル" },
    { "BOSS RUSH", "ボスラッシュ" }, { "BOSSES", "ボスあり" },
    { "THE HOST'S CHOICE IS USED", "ホスト側の設定が使われます" },
    { "WHEN YOU HOST, BOTH PLAYERS CAN PICK THE BOSSES", "ホストの時は、二人ともボスを選べます" }, { "REGION*", "地域*" },
    { "DC LANGUAGE*", "DC版の言語*" }, { "ARCADE DISC*", "ACのディスク*" },
    { "TEST MENU", "テストメニュー" }, { "RESTART THE GAME", "ゲームを再起動" },
    { "RESTART TO TAKE THE CHANGES", "再起動して変更を反映" },
    { "UPDATES", "アップデート" }, { "REMIND ME", "お知らせ" }, { "WHEN THERE'S A NEW VERSION", "新しいバージョンが出た時" },
    { "settings: UPDATE NOW", "アップデート" }, { "CHECK NOW", "今すぐ確認" }, { "CHECKING...", "確認中…" },
    { "YOU HAVE THE LATEST", "最新版です" }, { "COULDN'T CHECK", "確認できませんでした" }, { "%s IS OUT", "%sが公開されています" },
    { "settings: DONE", "メニューを閉じる" }, { "EXIT THE GAME", "ゲームを終了" },
    { "(NEW)", "（変更あり）" }, { "* NEEDS A RESTART", "* 再起動すると反映されます" },
    { "ARCADE ONLY", "アーケード版のみ" }, { "F2  (ARCADE ONLY)", "F2（アーケード版のみ）" },
    { "NETPLAY'S", "ネット対戦の設定" }, { "ENGLISH", "英語" }, { "JAPANESE", "日本語" },
    { "auto (usa)", "自動（米国）" }, { "auto (japan)", "自動（日本）" },
    { "japan", "日本" }, { "usa", "米国" }, { "export", "海外" }, { "korea", "韓国" },
    { "australia", "オーストラリア" }, { "asia", "アジア" }, { "europe", "ヨーロッパ" },
    /* the update's box */
    { "UPDATE", "アップデート" }, { "UPDATE NOW", "今すぐアップデート" }, { "LATER", "後で" }, { "DON'T REMIND ME", "今後知らせない" },
    { "OPEN THE PAGE", "ページを開く" }, { "CLOSE", "閉じる" },
    { "%s: UPDATE NOW", "%s：今すぐアップデート" }, { "%s IS OUT. YOU HAVE %s.", "%sが公開されました。現在は%sです。" },
    { "UPDATE NOW DOWNLOADS AND INSTALLS IT, THEN RESTARTS THE GAME.",
      "「今すぐアップデート」でダウンロードとインストールを行い、ゲームを再起動します。" },
    { "UPDATE NOW OPENS THE DOWNLOAD PAGE.", "「今すぐアップデート」でダウンロードページを開きます。" },
    { "THIS COPY CAN'T UPDATE ITSELF: %s.", "自動ではアップデートできません：%s。" },
    { "GET IT FROM THE RELEASES PAGE.", "リリースページからダウンロードしてください。" },
    { "%s WASN'T INSTALLED: %s.", "%sをインストールできませんでした：%s。" },
    { "NOTHING WAS CHANGED.", "何も変更されていません。" },
    { "%s IS INSTALLED. RESTARTING...", "%sをインストールしました。再起動します…" },
    { "DOWNLOADING %s", "%sをダウンロードしています" }, { "%d OF 100", "%d%%" },
    { "no connection to GitHub", "GitHubに接続できません" }, { "it isn't signed yet", "まだ署名されていません" },
    { "its signature is wrong", "署名が正しくありません" },
    { "this build has no key to check an update with", "このビルドには確認用の鍵がありません" },
    { "it isn't running from its AppImage", "AppImageから起動していません" },
    { "its folder can't be written to", "フォルダーに書き込めません" }, { "no memory", "メモリ不足です" },
    { "this system gives no random numbers.", "このシステムでは乱数を取得できません。" },
    { "the package isn't a zip", "パッケージがzipではありません" },
    { "the package isn't a .tar.gz", "パッケージが.tar.gzではありません" },
    { "the package's list of files is broken", "パッケージのファイル一覧が壊れています" },
    { "a name in the package is too long", "パッケージのファイル名が長すぎます" },
    { "the package is cut short", "パッケージが途中で切れています" },
    { "the package won't unpack", "パッケージを展開できません" },
    { "the package is broken", "パッケージが壊れています" },
    { "the package has no cvs2.exe", "パッケージにcvs2.exeがありません" },
    { "the package has no AppImage", "パッケージにAppImageがありません" },
    { "no thread for it", "処理を開始できません" },
    { "stopped", "中止しました" },
    { "the answer is too long", "応答が長すぎます" },
    { "no libcurl.so.4 on this system", "libcurl.so.4がありません" },
    { "libcurl.so.4 didn't start", "libcurl.so.4を開始できません" },
    /* the lobby's notes */
    { "That private lobby has closed", "そのロビーは閉じられました" },
    { "No private lobby has that code", "そのコードのロビーはありません" },
    { "Too many private lobbies are open. Try again later", "ロビーの数が上限です。後でもう一度どうぞ" },
    { "That private lobby is full", "そのロビーは満員です" },
    { "The lobby needs libcurl.so.4 on this system", "ロビーにはlibcurl.so.4が必要です" },
    { "You were away, so your game was closed", "操作がなかったため、募集を終了しました" },
    { "Both players need the same version", "2人とも同じバージョンが必要です" },
    { "They're not free now", "相手は今、対戦できません" },
    { "The private lobby closed: no matches for a while", "しばらく対戦がなく、ロビーが閉じられました" },
    { "Your account joined the lobby somewhere else", "別の場所で同じアカウントが接続しました" },
    { "This account is banned", "このアカウントは利用停止中です" },
    { "This device was signed out", "この機器はログアウトされました" },
    { "Your player name was changed. See your account page", "名前が変更されました。サイトをご覧ください" },
    { "Update the game to play online", "オンライン対戦にはゲームのアップデートが必要です" },
    { "The lobby closed the connection", "ロビーとの接続が切れました" },
    { "One of you has used up the relay for today", "本日の中継の利用上限に達しました" },
    { "The relay is off, and they don't want to play directly", "中継は停止中で、相手は直接接続を断りました" },
    { "Too many matches in a short time. Wait a few minutes.", "短時間の対戦が多すぎます。数分お待ちください。" },
    { "The other player left.", "相手が退出しました。" },
    { "The relay is off, and nobody answered in time", "中継は停止中で、時間内に返事がありませんでした" },
    { "The relay didn't answer. Try again.", "中継サーバーから応答がありません。もう一度お試しください。" },
    { "The other player didn't connect.", "相手が接続しませんでした。" },
    { "That code ran out", "コードの有効期限が切れました" },
    { "Too many tries. Wait a few minutes", "試行回数が多すぎます。数分お待ちください" },
    { "This player didn't agree to play directly", "相手が直接接続に同意しませんでした" },
    { "net_lobby isn't an address the lobby can use", "net_lobbyのアドレスが正しくありません" },
    { "There's no lobby code in that", "ロビーのコードが見つかりません" },
    /* why a match ended, or didn't start */
    { "The two sides run different versions of the game: both need the same release.",
      "ゲームのバージョンが違います。2人とも同じバージョンが必要です。" },
    { "The other side refused.", "相手に断られました。" },
    { "That game already has its second player.", "そのゲームにはすでに対戦相手がいます。" },
    { "The other side's settings could not be read.", "相手の設定を読み取れませんでした。" },
    { "The host's settings could not be read.", "ホストの設定を読み取れませんでした。" },
    { "The other side doesn't have the version you play.", "相手はあなたの版のゲームを持っていません。" },
    { "The two sides' netplay settings don't fit together.", "2人のネット対戦の設定が合いません。" },
    { "That code is old or not this game's: ask the host for its code again.",
      "コードが古いか、このゲームのものではありません。ホストにもう一度コードを聞いてください。" },
    { "The two games went out of step, so the match was stopped.", "ゲームの同期がずれたため、対戦を中止しました。" },
    { "One side's game data could not be read.", "片方のゲームデータを読み取れませんでした。" },
    { "The two sides' game data differ (another dump or version of the ROM or disc).",
      "2人のゲームデータが違います（ROMやディスクの版が別です）。" },
    { "For a long distance, Auto (prefer delay) can make it steadier.",
      "遠い相手とは「自動（遅延優先）」で安定することがあります。" },
    { "The connection to the other player was lost.", "相手との接続が切れました。" },
    { "the relay couldn't be found.", "中継サーバーが見つかりません。" },
    { "the relay didn't answer.", "中継サーバーから応答がありません。" },
    { "the network could not be opened.", "ネットワークを使用できません。" },
    { "Netplay stopped: a state it needed wasn't kept. See the log.",
      "対戦を中止しました。詳しくはログをご覧ください。" },
    { "another game", "別のゲーム" },
    { "the arcade's GDL-0007A", "アーケード版（GDL-0007A）" }, { "the arcade's GDL-0008", "アーケード版（GDL-0008）" },
    { "the Dreamcast version in Japanese", "ドリームキャスト版（日本語）" },
    { "the Dreamcast version in English (patch 1.2)", "ドリームキャスト版（英語）" },
    { "this network can't be searched for a game (no broadcast).", "このネットワークではゲームを探せません。" },
};

/* messages with something in them, one or two; the first that fits is used */
static const char* const said[][2] = {
    { "Netplay: %s", "ネット対戦：%s" },    /* before those that start with a name */
    { "%s is not a code or an address to join (IP:PORT).", "%sはコードでもアドレス（IP:PORT）でもありません。" },
    { "the relay %s is not an address (IP:PORT or NAME:PORT).", "中継サーバー%sのアドレスが正しくありません。" },
    { "%s can't play now", "%sは今、対戦できません" }, { "%s is in a match", "%sは対戦中です" },
    { "%s left the match", "%sが対戦から退出しました" }, { "%s left", "%sが退出しました" },
    { "%s didn't reply", "%sから返事がありません" }, { "%s isn't taking challenges", "%sは申し込みを受けていません" },
    { "%s has version %s", "%sのバージョンは%sです" },
    { "UDP port %s could not be opened.", "UDPポート%sを開けません。" },
    { "The host plays %s, whose data isn't here.", "ホストは%sで遊んでいますが、そのデータがありません。" },
    { "The lobby can't be reached now (%s)", "今はロビーに接続できません（%s）" },
    { "This account is %s", "このアカウントは利用できません：%s" },
    { "GitHub answered %s", "GitHubの応答：%s" }, { "no answer from GitHub (%s)", "GitHubから応答がありません（%s）" },
    { "%s couldn't be written (error %s)", "%sに書き込めません（エラー%s）" },
    { "%s couldn't be replaced (error %s)", "%sを置き換えられません（エラー%s）" },
    { "%s is a folder here", "%sという名前のフォルダーがあります" },
    { "the package has a file it shouldn't (%s)", "パッケージに不要なファイルがあります（%s）" },
    { "the package has too many files, or one twice (%s)", "パッケージのファイルが多すぎるか、重複しています（%s）" },
    { "a file in the package is broken (%s)", "パッケージのファイルが壊れています（%s）" },
    { "%s couldn't be written", "%sに書き込めません" }, { "%s couldn't be read", "%sを読み込めません" },
    { "%s couldn't be replaced", "%sを置き換えられません" },
    /* after a match */
    { "Their input stalled %s time (the longest %s s).", "相手の入力が%s回途切れました（最長%s秒）。" },
    { "Their input stalled %s times (the longest %s s).", "相手の入力が%s回途切れました（最長%s秒）。" },
    { "Their input paused briefly %s times.", "相手の入力が短く%s回止まりました。" },
};

static int system_ja;

void words_system(int japanese) {
    system_ja = japanese;
}

int words_japanese(void) {
    const char* set = config_get("menu_language");
    return set != NULL && strcmp(set, "ja") == 0 ? 1 : set != NULL && strcmp(set, "en") == 0 ? 0 : system_ja;
}

void words_turn(void) {
    config_set("menu_language", words_japanese() ? "en" : "ja");
}

static const char* find(const char* english) {
    size_t i;
    for (i = 0; words_japanese() && i < sizeof ja / sizeof ja[0]; i++) {
        if (strcmp(ja[i][0], english) == 0) {
            return ja[i][1];
        }
    }
    return NULL;
}

const char* tr(const char* english) {
    const char* s = find(english);
    return s != NULL ? s : english;
}

const char* tr_in(const char* where, const char* english) {
    char key[64];
    const char* s;
    snprintf(key, sizeof key, "%s: %s", where, english);
    s = find(key);
    return s != NULL ? s : tr(english);
}

/* text's parts that stand for the %s of form; 1 when the rest of it is the same */
static int parts(const char* text, const char* form, char out[2][200]) {
    int n = 0;
    out[0][0] = out[1][0] = 0;
    for (;;) {
        const char *gap = strstr(form, "%s"), *next, *end;
        size_t len = gap != NULL ? (size_t)(gap - form) : 0;
        if (gap == NULL) {
            return strcmp(text, form) == 0;
        }
        if (n == 2 || strncmp(text, form, len) != 0) {
            return 0;
        }
        text += len, form = gap + 2;
        next = strstr(form, "%s");
        if (next == NULL) {         /* the last one: all but the form's end */
            end = strlen(text) >= strlen(form) ? text + strlen(text) - strlen(form) : NULL;
        } else {                    /* up to the words between the two */
            char between[64];
            snprintf(between, sizeof between, "%.*s", (int)(next - form), form);
            end = strstr(text, between);
        }
        if (end == NULL || end == text) {
            return 0;
        }
        snprintf(out[n++], 200, "%.*s", (int)(end - text), text);
        text = end;
    }
}

const char* tr_said(const char* english) {
    static char out[4][800];
    static int turn;
    const char* s = find(english);
    const char* next;
    char part[2][200];
    size_t i;
    if (s != NULL || !words_japanese()) {
        return s != NULL ? s : english;
    }
    for (i = 0; i < sizeof said / sizeof said[0]; i++) {
        if (parts(english, said[i][0], part)) {
            int words = said[i][0][0] != '%';       /* a name comes first: it's never one of the menus' words */
            const char* first = words ? tr_said(part[0]) : part[0];
            turn = (turn + 1) % 4;
            snprintf(out[turn], sizeof out[turn], said[i][1], first, part[1]);
            return out[turn];
        }
    }
    if ((next = strstr(english, ". ")) != NULL) {      /* sentences: each by itself */
        char one[400], first[400];
        snprintf(one, sizeof one, "%.*s", (int)(next + 1 - english), english);
        snprintf(first, sizeof first, "%s", tr_said(one));
        snprintf(one, sizeof one, "%s", tr_said(next + 2));
        turn = (turn + 1) % 4;
        snprintf(out[turn], sizeof out[turn], "%s%s", first, one);
        return out[turn];
    }
    return english;
}
