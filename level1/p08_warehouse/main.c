#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define FILE_NAME "inventory.dat"
#define MODEL_LEN 32       // 货物型号最大长度（含'\0'）

static int ioErr = 0;      // 【改动】IO全局错误标记：遇到EOF/IO损坏置1，终止输入循环

// 货物链表节点（带指针，内存使用）
typedef struct GoodsNode {
    char model[MODEL_LEN];
    int count;
    struct GoodsNode* next;
} GoodsNode;

// 文件存储记录（无指针，用于二进制持久化）
typedef struct FileRecord {
    char model[MODEL_LEN];
    int count;
} FileRecord;

/**
 * @brief 清空输入缓冲区，遇到EOF标记IO错误
 */
void clearInputBuffer(void)
{
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
    {
        // 空循环
    }
    if (c == EOF)
    {
        ioErr = 1;  // 【改动】读到EOF，标记IO异常
    }
}

/**
 * @brief 安全读取整数，自动处理非数字输入 + EOF异常
 * @param prompt 提示文字
 * @return 读取到的整数；IO失败返回0并置ioErr
 */
int readSafeInt(const char* prompt)
{
    int val;
    printf("%s", prompt);

    while (1)
    {
        if (ioErr)
        {
            printf("\n【错误】输入流异常(EOF)，无法继续读取！\n");
            return 0;
        }
        int ret = scanf("%d", &val);
        if (ret == 1)
        {
            clearInputBuffer();
            break;
        }
        else if (ret == EOF)
        {
            ioErr = 1;
            clearInputBuffer();
            printf("\n【错误】输入流异常(EOF)！\n");
            return 0;
        }
        else
        {
            clearInputBuffer();
            printf("输入无效，请输入数字：");
        }
    }
    return val;
}

/**
 * @brief 安全读取字符串，限制长度，捕获EOF
 * @param prompt 提示文字
 * @param buffer 存放字符串的数组
 * @param maxLen buffer总大小
 */
void readSafeString(const char* prompt, char* buffer, int maxLen)
{
    char format[16];
    sprintf(format, "%%%ds", maxLen - 1);

    printf("%s", prompt);
    if (ioErr)
    {
        printf("\n【错误】输入流异常，无法读取型号！\n");
        buffer[0] = '\0';
        return;
    }
    int ret = scanf(format, buffer);
    if (ret == EOF)
    {
        ioErr = 1;
        printf("\n【错误】输入流异常(EOF)！\n");
        buffer[0] = '\0';
    }
    clearInputBuffer();
}

/**
 * @brief 创建新货物节点，初始化安全字符串
 */
GoodsNode* createGoods(const char* model, int count)
{
    GoodsNode* newNode = (GoodsNode*)malloc(sizeof(GoodsNode));
    if (newNode == NULL)
    {
        printf("内存分配失败！程序退出\n");
        exit(EXIT_FAILURE);
    }
    strncpy(newNode->model, model, MODEL_LEN - 1);
    newNode->model[MODEL_LEN - 1] = '\0';
    newNode->count = count;
    newNode->next = NULL;
    return newNode;
}

/**
 * @brief 按型号查找货物节点，strcmp精确匹配
 */
GoodsNode* findGoods(GoodsNode* head, const char* model)
{
    GoodsNode* p = head;
    while (p != NULL)
    {
        if (strcmp(p->model, model) == 0)
        {
            return p;
        }
        p = p->next;
    }
    return NULL;
}

/**
 * @brief 【改动新增】按型号删除节点（出库后数量为0时调用，进销存边界优化点）
 */
void delGoodsByModel(GoodsNode** head, const char* model)
{
    GoodsNode *p = *head, *prev = NULL;
    while (p != NULL)
    {
        if (strcmp(p->model, model) == 0)
        {
            if (prev == NULL)
            {
                *head = p->next;
            }
            else
            {
                prev->next = p->next;
            }
            free(p);
            printf("该型号库存已清零，自动移除记录\n");
            return;
        }
        prev = p;
        p = p->next;
    }
}

/**
 * @brief 打印存货清单
 */
void showInventory(GoodsNode* head)
{
    if (head == NULL)
    {
        printf("==== 当前库存为空 ====\n");
        return;
    }
    printf("==== 存货列表 ====\n");
    printf("%-20s %8s\n", "型号", "数量");
    GoodsNode* p = head;
    while (p != NULL)
    {
        printf("%-20s %8d\n", p->model, p->count);
        p = p->next;
    }
    printf("==================\n");
}

/**
 * @brief 入库：已有商品累加、新商品新增；检测int溢出
 */
void stockIn(GoodsNode** head)
{
    if (ioErr)
    {
        printf("IO异常，禁止入库操作\n");
        return;
    }
    char model[MODEL_LEN];
    readSafeString("请输入货物型号：", model, MODEL_LEN);
    if (ioErr || model[0] == '\0')
        return;

    int addNum = readSafeInt("请输入入库数量：");
    if (ioErr)
        return;
    if (addNum <= 0)
    {
        printf("入库数量必须大于0！\n");
        return;
    }

    GoodsNode* target = findGoods(*head, model);
    if (target != NULL)
    {
        if (target->count > INT_MAX - addNum)
        {
            printf("入库失败：加上该数量后库存将超出系统最大限制！\n");
            return;
        }
        target->count += addNum;
        printf("入库成功！%s 当前库存：%d\n", model, target->count);
    }
    else
    {
        GoodsNode* newNode = createGoods(model, addNum);
        newNode->next = *head;
        *head = newNode;
        printf("新增货物，入库成功！\n");
    }
}

/**
 * @brief 出库：扣减库存，库存为0自动删除节点（边界加分项，可注释掉delGoodsByModel行关闭）
 */
void stockOut(GoodsNode** head)
{
    if (ioErr)
    {
        printf("IO异常，禁止出库操作\n");
        return;
    }
    char model[MODEL_LEN];
    readSafeString("请输入货物型号：", model, MODEL_LEN);
    if (ioErr || model[0] == '\0')
        return;

    int outNum = readSafeInt("请输入出库数量：");
    if (ioErr)
        return;
    if (outNum <= 0)
    {
        printf("出库数量必须大于0！\n");
        return;
    }

    GoodsNode* target = findGoods(*head, model);
    if (target == NULL)
    {
        printf("该型号货物不存在！\n");
        return;
    }
    if (target->count < outNum)
    {
        printf("库存不足！现有库存：%d\n", target->count);
        return;
    }

    target->count -= outNum;
    printf("出库成功！%s 当前库存：%d\n", model, target->count);

    // ========= 【边界加分开关】库存清零自动删除记录 =========
    if (target->count == 0)
    {
        delGoodsByModel(head, model);
    }
    // 如果老师不要求删0库存，直接注释上面三行即可
}

/**
 * @brief 从二进制文件加载库存，区分【文件不存在】和【读取出错】两种情况
 */
GoodsNode* loadFromFile(void)
{
    FILE* fp = fopen(FILE_NAME, "rb");
    if (fp == NULL)
    {
        // 文件不存在属于正常场景，返回空链表，不报错
        return NULL;
    }

    GoodsNode* head = NULL;
    GoodsNode* tail = NULL;
    FileRecord temp;
    int readErr = 0;

    while (1)
    {
        size_t r = fread(&temp, sizeof(FileRecord), 1, fp);
        if (r == 0)
        {
            if (ferror(fp))
            {
                readErr = 1;
                printf("【警告】读取库存文件时发生IO错误！\n");
            }
            break;
        }
        // 【改动】保证FileRecord的model带结束符，防止脏字符串
        temp.model[MODEL_LEN - 1] = '\0';

        GoodsNode* newNode = createGoods(temp.model, temp.count);
        if (head == NULL)
        {
            head = newNode;
            tail = newNode;
        }
        else
        {
            tail->next = newNode;
            tail = newNode;
        }
    }
    fclose(fp);
    if (readErr)
    {
        freeList(head);
        return NULL;
    }
    return head;
}

/**
 * @brief 保存链表到二进制文件，校验fwrite、fclose返回值
 */
void saveToFile(GoodsNode* head)
{
    FILE* fp = fopen(FILE_NAME, "wb");
    if (fp == NULL)
    {
        printf("文件打开失败，无法保存库存！\n");
        return;
    }
    GoodsNode* p = head;
    FileRecord temp;
    int isSuccess = 1;

    while (p != NULL)
    {
        strncpy(temp.model, p->model, MODEL_LEN - 1);
        temp.model[MODEL_LEN - 1] = '\0';
        temp.count = p->count;

        if (fwrite(&temp, sizeof(FileRecord), 1, fp) != 1)
        {
            isSuccess = 0;
            break;
        }
        p = p->next;
    }
    if (fclose(fp) != 0)
    {
        isSuccess = 0;
    }
    if (isSuccess)
    {
        printf("库存数据已保存至文件！\n");
    }
    else
    {
        printf("【警告】保存数据时发生错误，部分数据可能丢失！\n");
    }
}

/**
 * @brief 释放整条链表内存，防止内存泄漏
 */
void freeList(GoodsNode* head)
{
    GoodsNode* p = head;
    GoodsNode* del;
    while (p != NULL)
    {
        del = p;
        p = p->next;
        free(del);
    }
}

/**
 * @brief 打印主菜单
 */
void showMenu(void)
{
    printf("\n===== 简单进销存系统 =====\n");
    printf("1. 显示存货列表\n");
    printf("2. 入库\n");
    printf("3. 出库\n");
    printf("4. 退出程序\n");
    printf("==========================\n");
}

int main(void)
{
    GoodsNode* inventory = loadFromFile();

    while (1)
    {
        // IO已经损坏，直接退出循环
        if (ioErr)
        {
            printf("\n输入流异常，程序强制退出\n");
            saveToFile(inventory);
            freeList(inventory);
            return 1;
        }
        showMenu();
        int select = readSafeInt("请输入选择：");
        if (ioErr)
            continue;

        switch (select)
        {
        case 1:
            showInventory(inventory);
            break;
        case 2:
            stockIn(&inventory);
            break;
        case 3:
            stockOut(&inventory);
            break;
        case 4:
            saveToFile(inventory);
            freeList(inventory);
            printf("程序退出\n");
            return 0;
        default:
            printf("输入选项无效，请重新选择！\n");
            break;
        }
    }
}
