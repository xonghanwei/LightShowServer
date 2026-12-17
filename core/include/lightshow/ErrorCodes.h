#ifndef LS_ERRORCODES_H
#define LS_ERRORCODES_H

namespace ls {

enum ErrorCode {
    Ok = 0,

    // 项目 / 配置
    ErrProjectInvalid    = 1001,
    ErrTypeNotRegistered = 1002,
    ErrEventTypeMismatch = 1003,
    ErrGatewayNotFound   = 1004,
    ErrClockInvalid      = 1005,

    // 外部控制
    ErrControlBadCommand = 2001,
    ErrControlDisabled   = 2002,

    // 网关 / Modbus（与 CommunicationTool 保持一致）
    GwBadFrame          = 4001,
    GwGatewayNotFound   = 4004,
    GwGatewayUnavailable= 4005,
    GwCommandNotFound   = 4041,
    GwPointNotFound     = 4042,
    GwPointReadOnly     = 4043,
    GwCallTimeout       = 4081,
    GwIoTimeout         = 4082,
    GwCanUnavailable    = 4091,
    GwIoUnavailable     = 4092
};

const char *errorText(int code);

} // namespace ls

#endif // LS_ERRORCODES_H
