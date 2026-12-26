// Synthetic fixtures for V6 Learning Accelerator v1 contract tests.
// Contains ONLY synthetic demo payloads (no real child names or study records).
#pragma once

namespace claw4::accelerator::fixtures {

inline constexpr const char* kTodaySummaryV1 = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade7",
  "semesterKey":"7-1",
  "today":"2026-12-26",
  "revision":12,
  "counts":{"questions":0,"cards":0,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[
    {"id":"chinese","label":"语文阅读","target":"1 篇"},
    {"id":"english","label":"英文时文阅读","target":"1 篇"},
    {"id":"math","label":"线下数学","target":"3 道普通题或 1 道难题"}
  ],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0
}
)JSON";

inline constexpr const char* kLegacySummaryTaskCount2 = R"JSON(
{
  "student":"demo_legacy",
  "name":"测试学生旧版",
  "grade":"grade8",
  "semesterKey":"8-2",
  "today":"2026-12-26",
  "revision":3,
  "counts":{"questions":20,"cards":15,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[],
  "availableCoins":50,
  "earned":50,
  "checkedToday":true,
  "streak":4,
  "taskCount":2,
  "completedCoreCount":2
}
)JSON";

inline constexpr const char* kCardMathBeishida = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade7",
  "semesterKey":"7-1",
  "today":"2026-12-26",
  "revision":12,
  "counts":{"questions":0,"cards":0,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[
    {"id":"chinese","label":"语文阅读","target":"1 篇"},
    {"id":"english","label":"英文时文阅读","target":"1 篇"},
    {"id":"math","label":"线下数学","target":"3 道普通题或 1 道难题"}
  ],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0,
  "subjects":[{"id":"math","name":"数学"},{"id":"chinese","name":"语文"}],
  "card":{
    "id":"卡_有理数_01",
    "grade":"grade7",
    "subject":"数学",
    "tag":"上册",
    "course":{
      "term":"7-1",
      "edition":"北师大版",
      "unit":"第二章 有理数及其运算",
      "topic":"cnm_001",
      "name":"正数与负数的概念"
    },
    "front":"**0** 是正数还是负数？\n判断 $|0|$ 与 $\\frac{-1}{2}$ 的大小。",
    "back":"0 既不是正数也不是负数。\n$|0| = 0 > -1/2$。",
    "review":false,
    "intervals":{"again":"1分钟后","hard":"5分钟后","good":"10分钟后","easy":"16天后"}
  }
}
)JSON";

inline constexpr const char* kCardsEmptyScope = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade7",
  "semesterKey":"7-1",
  "today":"2026-12-26",
  "revision":13,
  "counts":{"questions":0,"cards":1,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[
    {"id":"chinese","label":"语文阅读","target":"1 篇"},
    {"id":"english","label":"英文时文阅读","target":"1 篇"},
    {"id":"math","label":"线下数学","target":"3 道普通题或 1 道难题"}
  ],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0,
  "subjects":[]
}
)JSON";

inline constexpr const char* kQuestion3Options = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade7",
  "semesterKey":"7-1",
  "today":"2026-12-26",
  "revision":13,
  "counts":{"questions":0,"cards":1,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[
    {"id":"chinese","label":"语文阅读","target":"1 篇"},
    {"id":"english","label":"英文时文阅读","target":"1 篇"},
    {"id":"math","label":"线下数学","target":"3 道普通题或 1 道难题"}
  ],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0,
  "subjects":[{"id":"math","name":"数学"}],
  "question":{
    "id":"题_有理数_01",
    "grade":"grade7",
    "subject":"数学",
    "chapter":"第二章 有理数及其运算",
    "course":{
      "term":"7-1",
      "edition":"北师大版",
      "unit":"第二章 有理数及其运算",
      "topic":"cnm_001",
      "name":"正数与负数的概念"
    },
    "stem":"下列各数中，**小于** $0$ 的数是？",
    "options":["$3$","$-2$","$0$"]
  }
}
)JSON";

inline constexpr const char* kQuestion2OptionsLongText = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade9",
  "semesterKey":"9-1",
  "today":"2026-12-26",
  "revision":14,
  "counts":{"questions":1,"cards":1,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0,
  "subjects":[{"id":"chinese","name":"语文"}],
  "question":{
    "id":"chi_long_2opt",
    "grade":"grade9",
    "subject":"语文",
    "chapter":"第一单元 诗歌诵读",
    "course":{
      "term":"9-1",
      "edition":"部编人教统编版",
      "unit":"第一单元 诗歌诵读",
      "topic":"chi9_01",
      "name":"意象与朗读节奏"
    },
    "stem":"阅读下列超长文段节选：\n第一行：白日依山尽，黄河入海流。欲穷千里目，更上一层楼。\n第二行：大漠孤烟直，长河落日圆。长风破浪会有时，直挂云帆济沧海。\n第三行：请结合诗歌意象与情感基调，判断以下关于全诗写景与抒情关系的表述是否正确？",
    "options":[
      "表述完全正确：诗人借壮阔的自然景象寄托积极进取的胸怀",
      "表述有误：诗歌仅作客观白描，不包含任何主观志向抒发"
    ]
  }
}
)JSON";

inline constexpr const char* kQuestion4OptionsComplexFormula = R"JSON(
{
  "student":"demo_7",
  "name":"测试学生",
  "grade":"grade8",
  "semesterKey":"8-1",
  "today":"2026-12-26",
  "revision":15,
  "counts":{"questions":2,"cards":1,"offline":{}},
  "goals":{"questions":20,"cards":15},
  "offline":[],
  "availableCoins":0,
  "earned":0,
  "checkedToday":false,
  "streak":0,
  "taskCount":5,
  "completedCoreCount":0,
  "subjects":[{"id":"math","name":"数学"}],
  "question":{
    "id":"math_matrix_unsupported",
    "grade":"grade8",
    "subject":"数学",
    "chapter":"附加矩阵测试",
    "course":{
      "term":"8-1",
      "edition":"人教版",
      "unit":"第一章 测试",
      "topic":"m8_01",
      "name":"矩阵行列式"
    },
    "stem":"计算矩阵 $$\\begin{pmatrix} 1 & 2 \\\\ 3 & 4 \\end{pmatrix}$$ 的值",
    "options":["-2","2","10","0"]
  }
}
)JSON";

}  // namespace claw4::accelerator::fixtures
