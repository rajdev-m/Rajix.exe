#include <ntddk.h>
#include <kbdmou.h>
#include <wdf.h>
#include <initguid.h>

DEFINE_GUID(GUID_DEVINTERFACE_MOUSEFILTER,
    0x12345678, 0x1234, 0x1234, 0x12, 0x34, 0x12, 0x34, 0x12, 0x34, 0x12, 0x34);

#define IOCTL_MOUSEFILTER_SET_PARAMS \
    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)

#define MOUSEFILTER_Q16_ONE 65536L
#define MOUSEFILTER_Q16_MAX 983040L

typedef struct _MOUSE_FILTER_PARAMS {
    double Sensitivity;
    double Acceleration;
    double YMultiplier;
} MOUSE_FILTER_PARAMS, *PMOUSE_FILTER_PARAMS;

typedef struct _DEVICE_CONTEXT {
    CONNECT_DATA UpperConnectData;
    WDFSPINLOCK ParamsLock;
    LONG SensitivityQ16;
    LONG AccelerationQ16;
    LONG YMultiplierQ16;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DEVICE_CONTEXT, DeviceGetContext)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD MouseFilterEvtDeviceAdd;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL MouseFilterEvtIoDeviceControl;
EVT_WDF_IO_QUEUE_IO_INTERNAL_DEVICE_CONTROL MouseFilterEvtIoInternalDeviceControl;

static BOOLEAN
MouseFilterDoubleToQ16(
    _In_ const double *Value,
    _In_ ULONGLONG MinimumBits,
    _In_ ULONGLONG MaximumBits,
    _Out_ PLONG FixedValue
    )
{
    ULONGLONG bits;
    ULONGLONG significand;
    ULONG exponent;
    LONG unbiasedExponent;
    LONG shift;

    RtlCopyMemory(&bits, Value, sizeof(bits));
    if ((bits >> 63) != 0 || (bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL ||
        bits < MinimumBits || bits > MaximumBits) {
        return FALSE;
    }

    if (bits == 0) {
        *FixedValue = 0;
        return TRUE;
    }

    exponent = (ULONG)((bits >> 52) & 0x7ff);
    significand = (bits & 0x000fffffffffffffULL) | 0x0010000000000000ULL;
    unbiasedExponent = (LONG)exponent - 1023;
    shift = 36 - unbiasedExponent;
    if (shift <= 0 || shift >= 64) {
        return FALSE;
    }

    *FixedValue = (LONG)(significand >> shift);
    return TRUE;
}

static LONG
MouseFilterClampToLong(
    _In_ LONG64 Value
    )
{
    if (Value > MAXLONG) {
        return MAXLONG;
    }
    if (Value < MINLONG) {
        return MINLONG;
    }
    return (LONG)Value;
}

static LONG
MouseFilterScaleDelta(
    _In_ LONG Delta,
    _In_ LONG FactorQ16
    )
{
    return MouseFilterClampToLong(((LONG64)Delta * FactorQ16) / MOUSEFILTER_Q16_ONE);
}

static VOID
MouseFilterServiceCallback(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PMOUSE_INPUT_DATA InputDataStart,
    _In_ PMOUSE_INPUT_DATA InputDataEnd,
    _Inout_ PULONG InputDataConsumed
    )
{
    WDFDEVICE device;
    PDEVICE_CONTEXT deviceContext;
    PSERVICE_CALLBACK_ROUTINE upperService;
    LONG sensitivityQ16;
    LONG accelerationQ16;
    LONG yMultiplierQ16;
    PMOUSE_INPUT_DATA packet;

    device = WdfWdmDeviceGetWdfDeviceHandle(DeviceObject);
    deviceContext = DeviceGetContext(device);

    WdfSpinLockAcquire(deviceContext->ParamsLock);
    sensitivityQ16 = deviceContext->SensitivityQ16;
    accelerationQ16 = deviceContext->AccelerationQ16;
    yMultiplierQ16 = deviceContext->YMultiplierQ16;
    WdfSpinLockRelease(deviceContext->ParamsLock);

    for (packet = InputDataStart; packet != InputDataEnd; ++packet) {
        ULONGLONG absX;
        ULONGLONG absY;
        ULONGLONG speed;
        LONG acceleration;
        LONG factorQ16;
        LONG scaledY;

        if ((packet->Flags & MOUSE_MOVE_ABSOLUTE) != 0) {
            continue;
        }

        absX = packet->LastX < 0 ? (ULONGLONG)(-(LONG64)packet->LastX) : (ULONGLONG)packet->LastX;
        absY = packet->LastY < 0 ? (ULONGLONG)(-(LONG64)packet->LastY) : (ULONGLONG)packet->LastY;
        speed = absX > absY ? absX : absY;
        if (speed > 256) {
            speed = 256;
        }

        acceleration = (LONG)(((LONG64)accelerationQ16 * (LONG64)speed) / 256);
        factorQ16 = sensitivityQ16 + acceleration;
        if (factorQ16 > MOUSEFILTER_Q16_MAX) {
            factorQ16 = MOUSEFILTER_Q16_MAX;
        }

        packet->LastX = MouseFilterScaleDelta(packet->LastX, factorQ16);
        scaledY = MouseFilterScaleDelta(packet->LastY, factorQ16);
        packet->LastY = MouseFilterScaleDelta(scaledY, yMultiplierQ16);
    }

    upperService = (PSERVICE_CALLBACK_ROUTINE)deviceContext->UpperConnectData.ClassService;
    if (upperService != NULL) {
        upperService(
            deviceContext->UpperConnectData.ClassDeviceObject,
            InputDataStart,
            InputDataEnd,
            InputDataConsumed);
    } else {
        *InputDataConsumed = 0;
    }
}

NTSTATUS
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath
    )
{
    WDF_DRIVER_CONFIG config;

    WDF_DRIVER_CONFIG_INIT(&config, MouseFilterEvtDeviceAdd);
    return WdfDriverCreate(
        DriverObject,
        RegistryPath,
        WDF_NO_OBJECT_ATTRIBUTES,
        &config,
        WDF_NO_HANDLE);
}

NTSTATUS
MouseFilterEvtDeviceAdd(
    _In_ WDFDRIVER Driver,
    _Inout_ PWDFDEVICE_INIT DeviceInit
    )
{
    NTSTATUS status;
    WDFDEVICE device;
    WDF_OBJECT_ATTRIBUTES deviceAttributes;
    WDF_OBJECT_ATTRIBUTES lockAttributes;
    WDF_IO_QUEUE_CONFIG queueConfig;
    UNICODE_STRING sddl;
    PDEVICE_CONTEXT deviceContext;

    UNREFERENCED_PARAMETER(Driver);

    WdfFdoInitSetFilter(DeviceInit);
    WdfDeviceInitSetDeviceType(DeviceInit, FILE_DEVICE_MOUSE);

    RtlInitUnicodeString(&sddl, L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
    status = WdfDeviceInitAssignSDDLString(DeviceInit, &sddl);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&deviceAttributes, DEVICE_CONTEXT);
    status = WdfDeviceCreate(&DeviceInit, &deviceAttributes, &device);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    deviceContext = DeviceGetContext(device);
    RtlZeroMemory(deviceContext, sizeof(*deviceContext));
    deviceContext->SensitivityQ16 = MOUSEFILTER_Q16_ONE;
    deviceContext->YMultiplierQ16 = MOUSEFILTER_Q16_ONE;

    WDF_OBJECT_ATTRIBUTES_INIT(&lockAttributes);
    lockAttributes.ParentObject = device;
    status = WdfSpinLockCreate(&lockAttributes, &deviceContext->ParamsLock);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    status = WdfDeviceCreateDeviceInterface(
        device,
        &GUID_DEVINTERFACE_MOUSEFILTER,
        NULL);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchParallel);
    queueConfig.EvtIoDeviceControl = MouseFilterEvtIoDeviceControl;
    queueConfig.EvtIoInternalDeviceControl = MouseFilterEvtIoInternalDeviceControl;
    return WdfIoQueueCreate(device, &queueConfig, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
}

VOID
MouseFilterEvtIoDeviceControl(
    _In_ WDFQUEUE Queue,
    _In_ WDFREQUEST Request,
    _In_ size_t OutputBufferLength,
    _In_ size_t InputBufferLength,
    _In_ ULONG IoControlCode
    )
{
    NTSTATUS status;
    PDEVICE_CONTEXT deviceContext;
    PMOUSE_FILTER_PARAMS params;
    size_t bufferLength;
    LONG sensitivityQ16;
    LONG accelerationQ16;
    LONG yMultiplierQ16;

    UNREFERENCED_PARAMETER(OutputBufferLength);
    UNREFERENCED_PARAMETER(InputBufferLength);

    if (IoControlCode != IOCTL_MOUSEFILTER_SET_PARAMS) {
        WdfRequestComplete(Request, STATUS_INVALID_DEVICE_REQUEST);
        return;
    }

    status = WdfRequestRetrieveInputBuffer(
        Request,
        sizeof(MOUSE_FILTER_PARAMS),
        (PVOID *)&params,
        &bufferLength);
    if (!NT_SUCCESS(status)) {
        WdfRequestComplete(Request, status);
        return;
    }

    if (!MouseFilterDoubleToQ16(
            &params->Sensitivity,
            0x3fb999999999999aULL,
            0x4024000000000000ULL,
            &sensitivityQ16) ||
        !MouseFilterDoubleToQ16(
            &params->Acceleration,
            0,
            0x4014000000000000ULL,
            &accelerationQ16) ||
        !MouseFilterDoubleToQ16(
            &params->YMultiplier,
            0x3fb999999999999aULL,
            0x4024000000000000ULL,
            &yMultiplierQ16)) {
        WdfRequestComplete(Request, STATUS_INVALID_PARAMETER);
        return;
    }

    deviceContext = DeviceGetContext(WdfIoQueueGetDevice(Queue));
    WdfSpinLockAcquire(deviceContext->ParamsLock);
    deviceContext->SensitivityQ16 = sensitivityQ16;
    deviceContext->AccelerationQ16 = accelerationQ16;
    deviceContext->YMultiplierQ16 = yMultiplierQ16;
    WdfSpinLockRelease(deviceContext->ParamsLock);

    WdfRequestCompleteWithInformation(Request, STATUS_SUCCESS, 0);
}

VOID
MouseFilterEvtIoInternalDeviceControl(
    _In_ WDFQUEUE Queue,
    _In_ WDFREQUEST Request,
    _In_ size_t OutputBufferLength,
    _In_ size_t InputBufferLength,
    _In_ ULONG IoControlCode
    )
{
    NTSTATUS status;
    WDFDEVICE device;
    PDEVICE_CONTEXT deviceContext;
    PCONNECT_DATA connectData;
    size_t bufferLength;

    UNREFERENCED_PARAMETER(OutputBufferLength);
    UNREFERENCED_PARAMETER(InputBufferLength);

    device = WdfIoQueueGetDevice(Queue);
    deviceContext = DeviceGetContext(device);

    if (IoControlCode == IOCTL_INTERNAL_MOUSE_CONNECT) {
        if (deviceContext->UpperConnectData.ClassService != NULL) {
            WdfRequestComplete(Request, STATUS_SHARING_VIOLATION);
            return;
        }

        status = WdfRequestRetrieveInputBuffer(
            Request,
            sizeof(CONNECT_DATA),
            (PVOID *)&connectData,
            &bufferLength);
        if (!NT_SUCCESS(status)) {
            WdfRequestComplete(Request, status);
            return;
        }

        deviceContext->UpperConnectData = *connectData;
        connectData->ClassDeviceObject = WdfDeviceWdmGetDeviceObject(device);
        connectData->ClassService = (PVOID)MouseFilterServiceCallback;
    }

    if (!WdfRequestSend(Request, WdfDeviceGetIoTarget(device), WDF_NO_SEND_OPTIONS)) {
        WdfRequestComplete(Request, WdfRequestGetStatus(Request));
    }
}