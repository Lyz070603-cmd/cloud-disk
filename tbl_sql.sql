-- =====================================================================
--  云盘项目 MySQL 建表脚本（MySQL 5.7 / 8.0 均可）
--
--  与 CloudiskServer.cpp 里现有 SQL 一一对应：
--    INSERT INTO cloudisk.tbl_user(user_name, user_pwd) ...
--    SELECT user_pwd FROM cloudisk.tbl_user WHERE user_name = '...' LIMIT 1
--    SELECT signup_at FROM cloudisk.tbl_user WHERE user_name = '...'
--    REPLACE INTO cloudisk.tbl_user_token(user_name, user_token) ...
--    SELECT file_sha1, file_name, file_size, upload_at, last_update
--      FROM cloudisk.tbl_user_file WHERE user_name = '...' LIMIT n
--    INSERT INTO cloudisk.tbl_user_file(user_name, file_sha1, file_size, file_name) ...
--
--  用法（整库重建，会清空下面 4 张表的数据）：
--      mysql -uroot -p < tbl_sql.sql
--
--  如果你只想升级已有库、保留数据：不要跑本脚本，
--  直接执行文件末尾「附录 A」里的 ALTER 语句。
--
--  标注「预留」的字段/表当前代码不会读写，只是为了后续功能（回收站、
--  秒传去重、token 过期、分享等）不用再改表结构。
-- =====================================================================

CREATE DATABASE IF NOT EXISTS `cloudisk`
  DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
USE `cloudisk`;

SET NAMES utf8mb4;
SET FOREIGN_KEY_CHECKS = 0;

DROP TABLE IF EXISTS `tbl_user_token`;
DROP TABLE IF EXISTS `tbl_user_file`;
DROP TABLE IF EXISTS `tbl_file`;
DROP TABLE IF EXISTS `tbl_user`;

SET FOREIGN_KEY_CHECKS = 1;

-- ---------------------------------------------------------------------
-- 1. 用户表
-- ---------------------------------------------------------------------
CREATE TABLE `tbl_user` (
  `id`              int           NOT NULL AUTO_INCREMENT COMMENT '用户ID',
  `user_name`       varchar(64)   NOT NULL DEFAULT ''         COMMENT '登录用户名（唯一，代码按它查/插）',
  `user_pwd`        varchar(256)  NOT NULL DEFAULT ''         COMMENT 'crypt() 加密后的密码',
  `email`           varchar(128)  NOT NULL DEFAULT ''         COMMENT '邮箱（预留）',
  `phone`           varchar(32)   NOT NULL DEFAULT ''         COMMENT '手机号（预留）',
  `email_validated` tinyint       NOT NULL DEFAULT 0          COMMENT '邮箱是否验证 0否1是（预留）',
  `phone_validated` tinyint       NOT NULL DEFAULT 0          COMMENT '手机号是否验证 0否1是（预留）',
  `profile`         varchar(512)  NOT NULL DEFAULT ''         COMMENT '昵称/简介等（预留）',
  `signup_at`       datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '注册时间（/user/info 返回这个）',
  `last_active`     datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '最后活跃时间（预留）',
  `status`          tinyint       NOT NULL DEFAULT 0          COMMENT '0正常 1禁用 2锁定 3已删除（预留）',
  PRIMARY KEY (`id`),
  UNIQUE KEY `uk_user_name` (`user_name`),
  KEY `idx_status` (`status`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='用户表';

-- ---------------------------------------------------------------------
-- 2. 登录令牌表
--    注意：代码用的是 REPLACE INTO，依赖 user_name 上的唯一键
-- ---------------------------------------------------------------------
CREATE TABLE `tbl_user_token` (
  `id`         int          NOT NULL AUTO_INCREMENT,
  `user_name`  varchar(64)  NOT NULL DEFAULT '' COMMENT '用户名',
  `user_token` varchar(64)  NOT NULL DEFAULT '' COMMENT 'Token（当前是32位MD5+14位时间=46位，留到64）',
  `created_at` datetime     NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '签发时间（预留）',
  `expire_at`  datetime     DEFAULT NULL        COMMENT '过期时间，NULL=不过期（预留）',
  `status`     tinyint      NOT NULL DEFAULT 0  COMMENT '0有效 1失效（预留）',
  PRIMARY KEY (`id`),
  UNIQUE KEY `uk_user_name` (`user_name`),
  KEY `idx_token` (`user_token`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='用户登录令牌表';

-- ---------------------------------------------------------------------
-- 3. 用户文件表（文件列表 / 上传写库）
-- ---------------------------------------------------------------------
CREATE TABLE `tbl_user_file` (
  `id`             int           NOT NULL AUTO_INCREMENT,
  `user_name`      varchar(64)   NOT NULL DEFAULT '' COMMENT '所属用户',
  `file_sha1`      varchar(64)   NOT NULL DEFAULT '' COMMENT '文件SHA1（40位十六进制，留到64兼容SHA256）',
  `file_name`      varchar(256)  NOT NULL DEFAULT '' COMMENT '原始文件名',
  `file_size`      bigint        NOT NULL DEFAULT 0  COMMENT '文件大小（字节）',
  `file_type`      varchar(32)   NOT NULL DEFAULT '' COMMENT '扩展名/类型（预留）',
  `file_addr`      varchar(1024) NOT NULL DEFAULT '' COMMENT '实际存储路径（预留）',
  `upload_at`      datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP COMMENT '上传时间',
  `last_update`    datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '最后修改时间',
  `download_count` int           NOT NULL DEFAULT 0  COMMENT '下载次数（预留）',
  `status`         tinyint       NOT NULL DEFAULT 0  COMMENT '0正常 1回收站 2已删除（预留）',
  PRIMARY KEY (`id`),
  UNIQUE KEY `uk_user_file` (`user_name`, `file_sha1`),
  KEY `idx_user_status` (`user_name`, `status`),
  KEY `idx_status` (`status`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='用户文件表';

-- ---------------------------------------------------------------------
-- 4. 全局文件表
--    当前代码没有用到，留给「秒传 / 同一文件只存一份 / 引用计数」功能
-- ---------------------------------------------------------------------
CREATE TABLE `tbl_file` (
  `id`        int           NOT NULL AUTO_INCREMENT,
  `file_sha1` varchar(64)   NOT NULL DEFAULT '' COMMENT '文件SHA1（唯一，用于去重）',
  `file_name` varchar(256)  NOT NULL DEFAULT '' COMMENT '文件名',
  `file_size` bigint        NOT NULL DEFAULT 0  COMMENT '文件大小',
  `file_addr` varchar(1024) NOT NULL DEFAULT '' COMMENT '落盘路径',
  `ref_count` int           NOT NULL DEFAULT 1  COMMENT '被引用次数（预留）',
  `create_at` datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP,
  `update_at` datetime      NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
  `status`    tinyint       NOT NULL DEFAULT 0  COMMENT '0正常 1已删除（预留）',
  PRIMARY KEY (`id`),
  UNIQUE KEY `uk_file_sha1` (`file_sha1`),
  KEY `idx_status` (`status`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='全局文件表（预留：秒传/去重）';

-- =====================================================================
-- 附录 A：已有库只升级结构（保留数据）
--   如果之前建过 tbl_user_token 且 user_token 还是 char(40)，
--   跑下面这条改成 varchar(64)，否则 token（46位）会写不进去。
-- =====================================================================
ALTER TABLE `tbl_user_token`
  MODIFY COLUMN `user_token` varchar(64) NOT NULL DEFAULT '' COMMENT 'Token（46位，留到64）';

-- 想给已有库补上预留字段时按需执行（已存在会报 Duplicate column，可忽略）：
-- ALTER TABLE `tbl_user` ADD COLUMN `profile` varchar(512) NOT NULL DEFAULT '' COMMENT '昵称/简介（预留）';
-- ALTER TABLE `tbl_user` ADD COLUMN `last_active` datetime NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '最后活跃（预留）';
-- ALTER TABLE `tbl_user_file` ADD COLUMN `file_type` varchar(32) NOT NULL DEFAULT '' COMMENT '类型（预留）';
-- ALTER TABLE `tbl_user_file` ADD COLUMN `status` tinyint NOT NULL DEFAULT 0 COMMENT '0正常1回收站2删除（预留）';

-- =====================================================================
-- 附录 B：自检
-- =====================================================================
SELECT table_name, table_comment
  FROM information_schema.tables
 WHERE table_schema = 'cloudisk'
 ORDER BY table_name;

SELECT table_name, column_name, column_type
  FROM information_schema.columns
 WHERE table_schema = 'cloudisk'
   AND (table_name = 'tbl_user_token' OR column_name IN ('user_name','user_pwd','file_sha1','upload_at','last_update'))
 ORDER BY table_name, ordinal_position;